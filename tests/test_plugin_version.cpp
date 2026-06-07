#include "plugin/PluginVersion.h"
#include <cassert>
#include <iostream>

void test_compatible() {
    assert(compatible({1, 0}, {1, 0}));
    assert(compatible({1, 5}, {1, 3}));
    assert(!compatible({1, 0}, {2, 0}));
    assert(!compatible({2, 0}, {1, 0}));
    assert(!compatible({1, 0}, {1, 5}));
    std::cout << "PASS: test_compatible\n";
}

int main() {
    test_compatible();
    std::cout << "All PluginVersion tests passed!\n";
    return 0;
}
