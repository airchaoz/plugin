#pragma once
#include <string>
#include <memory>
#include <atomic>
#include <Poco/Net/LocalSocket.h>
#include <Poco/Net/LocalServerSocket.h>

#include "common/ShmChannel.h"
#include "common/Message.h"
#include "plugin_runtime/PluginLoader.h"

struct RuntimeConfig {
    std::string filterName;
    std::string libPath;
    std::string initConfig;
};

class PluginRuntime {
public:
    explicit PluginRuntime(const RuntimeConfig& config);
    ~PluginRuntime();

    void run();
    void stop();

private:
    RuntimeConfig config_;
    std::unique_ptr<ShmChannel> shm_;
    std::unique_ptr<PluginLoader> loader_;
    FilterPlugin* plugin_ = nullptr;

    Poco::Net::LocalServerSocket serverSocket_;
    std::unique_ptr<Poco::Net::LocalSocket> clientSocket_;
    std::atomic<bool> running_{true};

    uint32_t seq_ = 0;

    bool setupIpc();
    void handleMessage(const Message& msg);
    void executePlugin();

    std::string buildSocketPath() const;
};
