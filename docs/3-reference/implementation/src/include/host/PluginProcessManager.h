#pragma once
#include <string>
#include <map>
#include <memory>
#include <functional>
#include <Poco/Process.h>
#include <Poco/Net/LocalSocket.h>

#include "common/ShmChannel.h"
#include "common/Message.h"
#include "plugin/PluginState.h"

struct FilterDef {
    std::string name;
    std::string libPath;
    std::string config;
};

struct FilterProcess {
    std::string name;
    std::string libPath;
    std::string config;
    Poco::ProcessHandle handle;
    PluginState state;
    std::string lastError;

    std::unique_ptr<ShmChannel> shm;
    std::unique_ptr<Poco::Net::LocalSocket> socket;
};

struct ProcessManagerConfig {
    int max_restarts = 3;
    int restart_delay_ms = 1000;
    int connect_timeout_ms = 5000;
};

class PluginProcessManager {
public:
    using ProcessEventCallback = std::function<void(
        const std::string& name, PluginState state, const std::string& error)>;

    explicit PluginProcessManager(ProcessManagerConfig config = {});
    ~PluginProcessManager();

    void startAll(const std::vector<FilterDef>& filters);
    void start(const FilterDef& filter);
    void shutdownAll();

    Poco::Net::LocalSocket& getSocket(const std::string& name);
    ShmChannel& getShmChannel(const std::string& name);

    PluginState getState(const std::string& name) const;
    bool isRunning(const std::string& name) const;

    void setEventCallback(ProcessEventCallback cb);

private:
    ProcessManagerConfig config_;
    std::map<std::string, FilterProcess> processes_;
    ProcessEventCallback eventCb_;

    std::string buildShmName(const std::string& name) const;
    std::string buildSocketPath(const std::string& name) const;
    static Poco::Process::Args buildArgs(const FilterDef& filter);

    void launch(const FilterDef& filter);
    void waitForConnect(const std::string& name);
    void sendInitConfig(const std::string& name);
    void monitor(const std::string& name);
    void restart(const std::string& name);
    void setState(const std::string& name, PluginState state,
                  const std::string& error = "");
};
