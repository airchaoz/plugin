#include "common/Message.h"
#include <cassert>
#include <iostream>
#include <cstring>

void test_encode_decode() {
    Message msg;
    msg.type = MessageType::EXEC;
    msg.seq = 42;
    msg.payload = "hello";

    auto data = MessageCodec::encode(msg);
    auto decoded = MessageCodec::decode(data);

    assert(decoded.type == MessageType::EXEC);
    assert(decoded.seq == 42);
    assert(decoded.payload == "hello");
    std::cout << "PASS: test_encode_decode\n";
}

void test_empty_payload() {
    Message msg;
    msg.type = MessageType::DONE;
    msg.seq = 1;
    msg.payload = "";

    auto data = MessageCodec::encode(msg);
    auto decoded = MessageCodec::decode(data);

    assert(decoded.type == MessageType::DONE);
    assert(decoded.seq == 1);
    assert(decoded.payload.empty());
    std::cout << "PASS: test_empty_payload\n";
}

void test_large_payload() {
    Message msg;
    msg.type = MessageType::INIT;
    msg.seq = 999;
    msg.payload = std::string(10000, 'x');

    auto data = MessageCodec::encode(msg);
    auto decoded = MessageCodec::decode(data);

    assert(decoded.type == MessageType::INIT);
    assert(decoded.seq == 999);
    assert(decoded.payload.size() == 10000);
    std::cout << "PASS: test_large_payload\n";
}

void test_short_data_throws() {
    try {
        std::vector<char> bad = {'a', 'b'};
        MessageCodec::decode(bad);
        assert(false && "should have thrown");
    } catch (const std::runtime_error&) {
        std::cout << "PASS: test_short_data_throws\n";
    }
}

int main() {
    test_encode_decode();
    test_empty_payload();
    test_large_payload();
    test_short_data_throws();
    std::cout << "All Message tests passed!\n";
    return 0;
}
