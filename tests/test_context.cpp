#include "common/Context.h"
#include <cassert>
#include <iostream>
#include <cstring>

void test_set_get_string() {
    Context ctx;
    ctx.set("name", "hello");
    assert(ctx.has("name"));
    assert(ctx.getString("name") == "hello");
    std::cout << "PASS: test_set_get_string\n";
}

void test_set_get_blob() {
    Context ctx;
    std::vector<char> blob = {'a', 'b', 'c', 0, 'd', 'e'};
    ctx.set("blob", blob);
    auto result = ctx.getBlob("blob");
    assert(result.size() == 6);
    assert(memcmp(result.data(), blob.data(), 6) == 0);
    std::cout << "PASS: test_set_get_blob\n";
}

void test_errors() {
    Context ctx;
    ctx.setError("decoder", "decode failed");
    assert(ctx.hasError("decoder"));
    assert(ctx.getError("decoder") == "decode failed");
    assert(!ctx.hasError("encoder"));
    std::cout << "PASS: test_errors\n";
}

void test_serialize_roundtrip() {
    Context ctx;
    ctx.set("key1", "value1");
    ctx.set("key2", "value2");
    ctx.setError("node1", "error1");

    auto data = ctx.serialize();
    auto restored = Context::deserialize(data);

    assert(restored.getString("key1") == "value1");
    assert(restored.getString("key2") == "value2");
    assert(restored.getError("node1") == "error1");
    std::cout << "PASS: test_serialize_roundtrip\n";
}

void test_merge() {
    Context a;
    a.set("a_key", "a_val");
    a.setError("a_node", "a_err");

    Context b;
    b.set("b_key", "b_val");

    a.merge(b);
    assert(a.getString("a_key") == "a_val");
    assert(a.getString("b_key") == "b_val");
    assert(a.getError("a_node") == "a_err");
    std::cout << "PASS: test_merge\n";
}

void test_empty_context() {
    Context ctx;
    auto data = ctx.serialize();
    auto restored = Context::deserialize(data);
    assert(restored.keys().empty());
    std::cout << "PASS: test_empty_context\n";
}

int main() {
    test_set_get_string();
    test_set_get_blob();
    test_errors();
    test_serialize_roundtrip();
    test_merge();
    test_empty_context();
    std::cout << "All Context tests passed!\n";
    return 0;
}
