// stdlib
#include "constants.h"
#include <_abort.h>
#include <assert.h>
#include <cerrno>
#include <cstddef>
#include <netinet/in.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
// system
#include <fcntl.h>
#include <poll.h>
#include <sys/_types/_socklen_t.h>
#include <sys/_types/_ssize_t.h>
#include <sys/poll.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/ip.h>
// C++
#include <vector>

struct Conn {
    int fd = -1;
    // readiness fields
    bool want_read = false;
    bool want_write = false;
    bool want_close = false;

    std::vector<uint8_t> incoming;
    std::vector<uint8_t> outgoing;
};

static Conn *handle_accept(int fd) {
    sockaddr_in client_addr = {};
    socklen_t addrlen = sizeof(client_addr);

    int connfd = accept(fd, (sockaddr*)&client_addr, &addrlen);
    if (connfd < 0) {
        return NULL;
    }

    uint32_t ip = client_addr.sin_addr.s_addr;
    fprintf(stderr, "new client from %u.%u.%u.%u:%u\n",
        ip & 255, (ip >> 8) & 255, (ip >> 16) & 255, ip >> 24,
        ntohs(client_addr.sin_port)
    );

    // set new socket to be non blocking 
    fcntl(connfd, F_SETFL, fcntl(connfd, F_GETFL, 0) | O_NONBLOCK);

    Conn *conn = new Conn();
    conn->fd = connfd;
    conn->want_read = true;
    return conn;
}

// append to the back
static void buf_append(std::vector<uint8_t> &buf, const uint8_t *data, size_t len) {
    buf.insert(buf.end(), data, data + len);
}
// remove from the front
static void buf_consume(std::vector<uint8_t> &buf, size_t n) {
    buf.erase(buf.begin(), buf.begin() + n);
}

static bool try_one_request(Conn *conn) {
    // standard message parsing
    // Header
    if (conn->incoming.size() < 4) {
        return false;
    }
    uint32_t len = 0;
    memcpy(&len, conn->incoming.data(), 4);
    if (len > letscRedis::K_MAX_MSG) {
        conn->want_close = true;
        return false;
    }

    // Body
    if (4 + len > conn->incoming.size()) {
        return false;
    }
    const uint8_t *request = &conn->incoming[4];

    printf("client says: len:%d data:%.*s\n",
        len, len < 100 ? len : 100, request);

    // Generate response 
    buf_append(conn->outgoing, (uint8_t*)&len, 4);
    buf_append(conn->outgoing, request, len);

    // Remove message from incoming 
    buf_consume(conn->incoming, 4 + len);
    return true;
}

static void handle_read(Conn *conn) {
    // Non blocking read
    uint8_t buffer[64 * 1024];
    ssize_t rv = read(conn->fd, buffer, sizeof(buffer));
    if (rv < 0 && errno == EAGAIN) {
        return; // actually not ready
    }
    if (rv < 0) {
        conn->want_close = true; // error
        return;
    }
    // handle EOF
    if (rv == 0) {
        if (conn->incoming.size() == 0) {
            printf("client closed");
        } else {
            printf("unexpected EOF");
        }
        conn->want_close = true;
        return; // want close
    }

    // Add new data to incoming buffer
    buf_append(conn->incoming, buffer, (size_t)rv);

    // Try to parse buffer, process msg, remove message from incoming
    while (try_one_request(conn)) {} 

    // toggle connection read -> write for next state
    if (conn->outgoing.size() > 0) {
        conn->want_read = false;
        conn->want_write = true;

        return handle_read(conn); // if we have stuff pending, just go straight to write
    }
}

static void handle_write(Conn *conn) {
    assert(conn->outgoing.size() > 0);
    ssize_t rv = write(conn->fd, &conn->outgoing[0], conn->outgoing.size());
    if (rv < 0 && errno == EAGAIN) { // not ready
        return;
    }
    if (rv < 0) {
        conn->want_close = true; // error
        return;
    }

    buf_consume(conn->outgoing, (size_t)rv);

    // wrote out all outgoing msg. toggle back to read state
    if (conn->outgoing.size() == 0) {
        conn->want_write = false;
        conn->want_read = true;
    }
}

int main() {
    // the listening socket
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        printf("socket()");
        abort();
    }
    int val = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &val, sizeof(val));

    // bind
    struct sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = ntohs(1234);
    addr.sin_addr.s_addr = ntohl(0);    // wildcard address 0.0.0.0
    int rv = bind(fd, (const sockaddr *)&addr, sizeof(addr));
    if (rv) {
        printf("bind()");
        abort();
    }

    // listen
    rv = listen(fd, SOMAXCONN);
    if (rv) {
        printf("listen()");
        abort();
    }

    // set listening socket to be non blocking 
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);

    std::vector<Conn *> fd2conn; // mapping of all client connections
    std::vector<struct pollfd> pollargs; // event loop

    while (true) {
        pollargs.clear();

        struct pollfd pfd = {fd, POLLIN, 0};
        pollargs.push_back(pfd);

        for (Conn *conn : fd2conn) {
            if (!conn) {
                continue;
            }

            struct pollfd pfd = {conn->fd, POLLERR, 0};
            if (conn->want_read) {
                pfd.events |= POLLIN;
            }
            if (conn->want_write) {
                pfd.events |= POLLOUT;
            }
            pollargs.push_back(pfd);
        }
        
        // readiness check
        int rv = poll(pollargs.data(), (nfds_t)pollargs.size(), -1);
        if (rv < 0 && errno == EINTR) {
            continue;
        }

        if (rv < 0) {
            printf("poll");
            abort();
        }

        // note down listening sockets
        if (pollargs[0].revents) {
            if (Conn *conn = handle_accept(fd)) {
                if (fd2conn.size() <= (size_t)conn->fd) {
                    fd2conn.resize(conn->fd + 1);
                }
                fd2conn[conn->fd] = conn;
            }
        }

        // handle ready sockets 
        for (int i = 1; i < pollargs.size(); i++){
            uint32_t ready = pollargs[i].revents;
            Conn *conn = fd2conn[pollargs[i].fd];
            // open sockets put to work
            if (ready & POLLIN) {
                handle_read(conn);
            }
            if (ready & POLLOUT) {
                handle_write(conn);
            }

            // close socket 
            if (conn->want_close || (ready & POLLERR)) {
                close(conn->fd);
                fd2conn[conn->fd] = NULL;
                delete conn;
            }
        }
        
    }
    return 0;
}