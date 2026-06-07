#include "common/ShmChannel.h"
#include <cassert>
#include <iostream>
#include <cstring>

void test_create_and_write() {
    ShmChannel writer("test_shm", true);
    std::vector<char> data = {'h', 'e', 'l', 'l', 'o'};
    writer.writeInput(data);
    std::cout << "PASS: test_create_and_write\n";
}

void test_read_write_roundtrip() {
    ShmChannel writer("test_shm2", true);
    std::vector<char> input = {'t', 'e', 's', 't'};
    writer.writeInput(input);

    ShmChannel reader("test_shm2", false);
    auto readback = reader.readInput();
    assert(readback.size() == 4);
    assert(memcmp(readback.data(), input.data(), 4) == 0);
    std::cout << "PASS: test_read_write_roundtrip\n";
}

void test_output_roundtrip() {
    ShmChannel writer("test_shm3", true);
    std::vector<char> output = {'o', 'u', 't'};
    writer.writeOutput(output);

    ShmChannel reader("test_shm3", false);
    auto readback = reader.readOutput();
    assert(readback.size() == 3);
    assert(memcmp(readback.data(), output.data(), 3) == 0);
    std::cout << "PASS: test_output_roundtrip\n";
}

void test_overflow_throws() {
    ShmChannel writer("test_shm4", true);
    std::vector<char> big(ShmLayout::DATA_SIZE + 1, 'x');
    try {
        writer.writeInput(big);
        assert(false && "should have thrown");
    } catch (const std::runtime_error&) {
        std::cout << "PASS: test_overflow_throws\n";
    }
}

void test_is_valid() {
    ShmChannel writer("test_shm5", true);
    assert(writer.isValid());
    ShmChannel reader("test_shm5", false);
    assert(reader.isValid());
    std::cout << "PASS: test_is_valid\n";
}

void test_uncreated_throws() {
    try {
        ShmChannel reader("test_shm_nonexistent", false);
        assert(false && "should have thrown");
    } catch (const std::runtime_error&) {
        std::cout << "PASS: test_uncreated_throws\n";
    }
}

int main() {
    test_create_and_write();
    test_read_write_roundtrip();
    test_output_roundtrip();
    test_overflow_throws();
    test_is_valid();
    test_uncreated_throws();
    std::cout << "All ShmChannel tests passed!\n";
    return 0;
}
