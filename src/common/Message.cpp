#include "common/Message.h"
#include <cstring>
#include <stdexcept>
#include <Poco/Net/StreamSocket.h>
#include <Poco/Timespan.h>

std::vector<char> MessageCodec::encode(const Message& msg) {
    std::vector<char> buf;
    buf.resize(1 + 4 + 4 + msg.payload.size());
    size_t pos = 0;

    buf[pos++] = static_cast<char>(msg.type);

    for (int i = 3; i >= 0; i--) {
        buf[pos + i] = static_cast<char>((msg.seq >> (8 * (3 - i))) & 0xFF);
    }
    pos += 4;

    uint32_t plen = static_cast<uint32_t>(msg.payload.size());
    for (int i = 3; i >= 0; i--) {
        buf[pos + i] = static_cast<char>((plen >> (8 * (3 - i))) & 0xFF);
    }
    pos += 4;

    if (!msg.payload.empty()) {
        memcpy(&buf[pos], msg.payload.data(), msg.payload.size());
    }

    return buf;
}

Message MessageCodec::decode(const std::vector<char>& data) {
    if (data.size() < 9) {
        throw std::runtime_error("Message too short");
    }

    Message msg;
    size_t pos = 0;

    msg.type = static_cast<MessageType>(static_cast<uint8_t>(data[pos++]));
    msg.seq = 0;
    for (int i = 0; i < 4; i++) {
        msg.seq = (msg.seq << 8) | static_cast<uint8_t>(data[pos + i]);
    }
    pos += 4;

    uint32_t plen = 0;
    for (int i = 0; i < 4; i++) {
        plen = (plen << 8) | static_cast<uint8_t>(data[pos + i]);
    }
    pos += 4;

    if (plen > 0) {
        if (pos + plen > data.size()) {
            throw std::runtime_error("Message payload truncated");
        }
        msg.payload.assign(data.begin() + pos, data.begin() + pos + plen);
    }

    return msg;
}

MessageStream::MessageStream(Poco::Net::StreamSocket& socket)
    : socket_(socket) {}

void MessageStream::send(const Message& msg) {
    auto data = MessageCodec::encode(msg);
    uint32_t len = static_cast<uint32_t>(data.size());

    char header[4];
    for (int i = 3; i >= 0; i--) {
        header[i] = static_cast<char>((len >> (8 * (3 - i))) & 0xFF);
    }

    socket_.sendBytes(header, 4);
    socket_.sendBytes(data.data(), data.size());
}

bool MessageStream::tryReceive(Message& msg, int timeoutMs) {
    if (!socket_.poll(Poco::Timespan(timeoutMs * 1000), Poco::Net::Socket::SELECT_READ)) {
        return false;
    }

    msg = receive();
    return true;
}

Message MessageStream::receive() {
    char header[4];
    int n = socket_.receiveBytes(header, 4);
    if (n <= 0) throw std::runtime_error("connection closed");
    if (static_cast<size_t>(n) < 4) throw std::runtime_error("incomplete header");

    uint32_t len = 0;
    for (int i = 0; i < 4; i++) {
        len = (len << 8) | static_cast<uint8_t>(header[i]);
    }

    std::vector<char> buf(len);
    size_t total = 0;
    while (total < len) {
        n = socket_.receiveBytes(buf.data() + total, static_cast<int>(len - total));
        if (n <= 0) throw std::runtime_error("connection closed during payload read");
        total += n;
    }

    return MessageCodec::decode(buf);
}
