# Compiler + Flags
CXX = clang++
CXXFLAGS = -Wall -Wextra -std=c++17

# Shared sources + headers
HASHTABLE_SRC = hastable.cpp
HASHTABLE_HDR = hashtable.h

# Individual targets
TARGET_SERVER = server
TARGET_SERVER_MSG = server-msg
TARGET_SERVER_SIMPLE = server-simple
TARGET_CLIENT = client

# Default rule that compiles both server and target
all: $(TARGET_SERVER) $(TARGET_SERVER_MSG) $(TARGET_SERVER_SIMPLE) $(TARGET_CLIENT)

# Indv Rule to target only server
$(TARGET_SERVER): server.cpp $(HASHTABLE_SRC) $(HASHTABLE_HDR)
		$(CXX) $(CXXFLAGS) -o $(TARGET_SERVER) server.cpp $(HASHTABLE_SRC)

$(TARGET_SERVER_MSG): server-msg.cpp 
		$(CXX) $(CXXFLAGS) -o $(TARGET_SERVER_MSG) server-msg.cpp

$(TARGET_SERVER_SIMPLE): server-simple.cpp 
		$(CXX) $(CXXFLAGS) -o $(TARGET_SERVER_SIMPLE) server-simple.cpp

$(TARGET_CLIENT): client.cpp
		$(CXX) $(CXXFLAGS) -o ${TARGET_CLIENT} client.cpp

# Clean up
.PHONY: clean
clean:
		rm -f $(TARGET_SERVER) $(TARGET_SERVER_MSG) $(TARGET_SERVER_SIMPLE) $(TARGET_CLIENT)
