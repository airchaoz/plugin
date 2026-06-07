#include "common/Context.h"
#include "common/Message.h"
#include "common/ShmChannel.h"
#include "plugin/PluginVersion.h"
#include "plugin/PluginState.h"
#include <cassert>
#include <iostream>
#include <cstring>
#include <thread>
#include <chrono>

void test_context_serialization() {
    Context ctx;
    ctx.set("key1", "value1");
    ctx.set("key2", std::vector<char>({'b', 'l', 'o', 'b'}));
    ctx.setError("node1", "error1");

    auto data = ctx.serialize();
    auto restored = Context::deserialize(data);

    assert(restored.getString("key1") == "value1");
    assert(restored.getError("node1") == "error1");
    std::cout << "PASS: test_context_serialization\n";
}

void test_plugin_version() {
    assert(PluginVersion{1, 0}.major == 1);
    assert(compatible({1, 0}, {1, 0}));
    assert(!compatible({1, 0}, {2, 0}));
    std::cout << "PASS: test_plugin_version\n";
}

void test_shm_roundtrip() {
    ShmChannel writer("int_test_shm", true);
    std::vector<char> input = {'h', 'e', 'l', 'l', 'o'};
    writer.writeInput(input);

    ShmChannel reader("int_test_shm", false);
    auto output = reader.readInput();
    assert(output.size() == 5);
    assert(memcmp(output.data(), input.data(), 5) == 0);
    std::cout << "PASS: test_shm_roundtrip\n";
}

void test_message_codec() {
    Message msg{MessageType::EXEC, 42, "test_payload"};
    auto data = MessageCodec::encode(msg);
    auto decoded = MessageCodec::decode(data);
    assert(decoded.type == MessageType::EXEC);
    assert(decoded.seq == 42);
    assert(decoded.payload == "test_payload");
    std::cout << "PASS: test_message_codec\n";
}

int main() {
    test_context_serialization();
    test_plugin_version();
    test_shm_roundtrip();
    test_message_codec();
    std::cout << "\nAll integration-level unit tests passed!\n";
    return 0;
}
