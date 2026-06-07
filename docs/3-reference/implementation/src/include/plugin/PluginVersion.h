#pragma once
#include <cstdint>

struct PluginVersion {
    uint32_t major;
    uint32_t minor;
};

inline bool compatible(const PluginVersion& host, const PluginVersion& plugin) {
    return host.major == plugin.major && host.minor >= plugin.minor;
}
