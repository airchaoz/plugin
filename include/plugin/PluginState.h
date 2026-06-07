#pragma once
#include <cstdint>

enum class PluginState : uint8_t {
    CREATED     = 0,
    LOADED      = 1,
    INITIALIZED = 2,
    RUNNING     = 3,
    FINALIZED   = 4,
    TERMINATED  = 5,
    ERROR       = 6,
};
