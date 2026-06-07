#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <Poco/Net/StreamSocket.h>

enum class MessageType : uint8_t {
    INIT     = 0,
    EXEC     = 1,
    DONE     = 2,
    ERROR    = 3,
    SHUTDOWN = 4,
};

struct Message {
    MessageType type;
    uint32_t    seq;
    std::string payload;
};

class MessageCodec {
public:
    static std::vector<char> encode(const Message& msg);
    static Message decode(const std::vector<char>& data);
};

class MessageStream {
public:
    explicit MessageStream(Poco::Net::StreamSocket& socket);

    void send(const Message& msg);
    bool tryReceive(Message& msg, int timeoutMs);
    Message receive();

private:
    Poco::Net::StreamSocket& socket_;
};
