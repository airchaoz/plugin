#pragma once
#include <string>
#include <memory>
#include <atomic>
#include <Poco/Net/StreamSocket.h>
#include <Poco/Net/ServerSocket.h>

#include "common/ShmChannel.h"
#include "common/Message.h"
#include "plugin_runtime/PluginLoader.h"

struct RuntimeConfig {
    std::string filterName;
    std::string libPath;
    std::string initConfig;
    int port;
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

    Poco::Net::ServerSocket serverSocket_;
    std::unique_ptr<Poco::Net::StreamSocket> clientSocket_;
    std::atomic<bool> running_{true};

    bool setupIpc();
    void handleMessage(const Message& msg);
    void executePlugin();
};
