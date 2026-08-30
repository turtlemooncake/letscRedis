#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <sys/_types/_socklen_t.h>
#include <sys/_types/_ssize_t.h>
#include <sys/socket.h> 
#include <netinet/in.h>
#include <cstdlib> 
#include <unistd.h>
#include <vector>
#include "constants.h"

static void doWork(int connHandle) {
    char readBuffer[64] = {};
    ssize_t sizeOfMsg = read(connHandle, readBuffer, sizeof(readBuffer)-1);

    if (sizeOfMsg < 0) {
        printf("read() error");
        return;
    }

    printf("client says: %s\n", readBuffer);

    char writeBuffer[] = "world";
    // fyi c++ code is std::string writeBuffer = "world";
    write(connHandle, writeBuffer, strlen(writeBuffer));
}

static int32_t read_full(int handle, char *buf, size_t n) {
    while (n > 0) {
        ssize_t rv = read(handle, buf, n);

        if (rv <= 0) {
            return -1;
        }

        assert((size_t)rv <= n);
        n -= (size_t)rv;
        buf += rv;
    }

    return 0;
}

static int32_t write_all(int handle, char *buf, size_t n) {
    while (n > 0) {
        ssize_t rv = write(handle, buf, n);
        if (rv <= 0) {
            return -1;
        }

        assert((size_t)rv <= n);
        n -= (size_t)rv;
        buf += rv;
    }

    return 0;
}

static int32_t one_request(int connHandle) {
    // 4 byte request header
    char readBuffer[4 + letscRedis::K_MAX_MSG];
    errno = 0;

    int32_t err = read_full(connHandle, readBuffer, 4);
    if (err) {
        if (errno == 0) {
            printf("EOF");
        } else {
            printf("read() error");
        }
        return err;
    }

    uint32_t len = 0;
    memcpy(&len, readBuffer, 4);
    if (len > letscRedis::K_MAX_MSG){
        printf("too long");
        return -1;
    }

    // request body
    err = read_full(connHandle, &readBuffer[4], len);
    if (err) {
        printf("read() error");
        return err;
    }

    // result
    printf("client says: %.*s\n", len, &readBuffer[4]);

    // reply to client 
    const char reply[] = "world";
    char replyBuffer[4 + sizeof(reply)];
    len = (uint32_t)strlen(reply);

    // header
    memcpy(replyBuffer, &len, 4);
    //body
    memcpy(&replyBuffer[4], reply, len);

    return write_all(connHandle, replyBuffer, 4 + len);
}

int main() {
    std::cout << "server start" << std::endl;

    // create socket handle
    // socket is an int bc it is just file descriptor - index of socket 
    // inside OS's private array of sockets (socket just a data structure file)
    int handle = socket(AF_INET, SOCK_STREAM, 0);

    // configure socket options
    int val = 1;
    setsockopt(handle, SOL_SOCKET, SO_REUSEADDR, &val, sizeof(val));

    // bind to ip addr
    sockaddr_in addr = {}; // sockaddr_in = c data structure that stores ip addr and port number
    addr.sin_family = AF_INET;
    addr.sin_port = htons(1234); // port #
    addr.sin_addr.s_addr = htonl(0); // wildcard IP 0.0.0.0

    int rv = bind(handle, (sockaddr *)&addr, sizeof(addr));
    if (rv) {
        exit(EXIT_FAILURE);
    }

    // hoist socket to listen. step where socket is actually created
    rv = listen(handle, SOMAXCONN); 
    if (rv) {
        exit(EXIT_FAILURE);
    }

    while (true) {
        sockaddr_in client_addr = {};
        socklen_t addrlen = sizeof(client_addr);

        int connHandle = accept(handle, (sockaddr *)&client_addr, &addrlen);
        // fyi c++ code also valid is int accept(int handle, sockaddr& client_addr, socklen_t& addrlen);

        if (connHandle < 0) {
            continue; // error i guess
        }

        //doWork(connHandle);

        while (true) {
            int32_t err = one_request(connHandle);
            if (err) {
                break;
            }
        }

        close(connHandle);
    }
}
