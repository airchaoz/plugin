#pragma once
#include <string>
#include <chrono>

#include "common/Context.h"
#include "common/Message.h"
#include "host/PluginProcessManager.h"

struct ShmProxyConfig {
    std::chrono::milliseconds timeout{5000};
    int max_retries{0};
};

class ShmProxy {
public:
    ShmProxy(const std::string& filterName,
             PluginProcessManager& mgr,
             ShmProxyConfig config = {});

    void process(Context& ctx);

    const std::string& filterName() const { return filterName_; }

private:
    std::string filterName_;
    PluginProcessManager& mgr_;
    ShmProxyConfig config_;

    uint32_t seq_ = 0;

    std::vector<char> serializeContext(const Context& ctx) const;
    Context deserializeContext(const std::vector<char>& data) const;
    void mergeContext(Context& target, const Context& source) const;
};
