#include "host/PluginProcessManager.h"
#include <iostream>
#include <thread>
#include <chrono>
#include <Poco/Process.h>
#include <Poco/Net/StreamSocket.h>

PluginProcessManager::PluginProcessManager(ProcessManagerConfig config)
    : config_(config) {}

PluginProcessManager::~PluginProcessManager() {
    shutdownAll();
}

std::string PluginProcessManager::buildShmName(const std::string& name) const {
    return "/plugin_" + name + "_shm";
}

std::string PluginProcessManager::buildSocketPath(const std::string& name) const {
    return "/tmp/plugin_" + name + ".sock";
}

Poco::Process::Args PluginProcessManager::buildArgs(const FilterDef& filter) {
    Poco::Process::Args args;
    args.push_back("--name");
    args.push_back(filter.name);
    args.push_back("--lib");
    args.push_back(filter.libPath);
    args.push_back("--config");
    args.push_back(filter.config);
    return args;
}

void PluginProcessManager::launch(const FilterDef& filter) {
    auto args = buildArgs(filter);
    Poco::ProcessHandle handle = Poco::Process::launch(
        "./build/src/plugin_runtime/plugin_process", args);

    auto& proc = processes_[filter.name];
    proc.name = filter.name;
    proc.libPath = filter.libPath;
    proc.config = filter.config;
    proc.handle = handle;
    proc.state = PluginState::CREATED;
    proc.lastError = "";

    proc.shm = std::make_unique<ShmChannel>(filter.name, true);

    setState(filter.name, PluginState::LOADED);
}

void PluginProcessManager::waitForConnect(const std::string& name) {
    auto& proc = processes_[name];

    Poco::Net::SocketAddress addr(buildSocketPath(name));
    proc.socket = std::make_unique<Poco::Net::LocalSocket>();

    int retries = config_.connect_timeout_ms / 200;
    bool connected = false;

    for (int i = 0; i < retries; i++) {
        try {
            proc.socket->connect(addr, 200000);
            connected = true;
            break;
        } catch (const Poco::Exception&) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
    }

    if (!connected) {
        throw std::runtime_error("connect timeout for " + name);
    }
}

void PluginProcessManager::sendInitConfig(const std::string& name) {
    auto& proc = processes_[name];
    MessageStream ms(*proc.socket);

    Message initMsg;
    initMsg.type = MessageType::INIT;
    initMsg.seq = 1;
    initMsg.payload = proc.config;
    ms.send(initMsg);

    Message reply = ms.receive();
    if (reply.type == MessageType::ERROR) {
        throw std::runtime_error("init failed for " + name + ": " + reply.payload);
    }

    setState(name, PluginState::INITIALIZED);
}

void PluginProcessManager::start(const FilterDef& filter) {
    try {
        launch(filter);
        waitForConnect(filter.name);
        sendInitConfig(filter.name);
    } catch (const std::exception& e) {
        setState(filter.name, PluginState::ERROR, e.what());
        throw;
    }
}

void PluginProcessManager::startAll(const std::vector<FilterDef>& filters) {
    for (const auto& filter : filters) {
        start(filter);
    }
}

void PluginProcessManager::shutdownAll() {
    for (auto& [name, proc] : processes_) {
        if (proc.state == PluginState::ERROR ||
            proc.state == PluginState::TERMINATED) {
            continue;
        }

        try {
            if (proc.socket) {
                MessageStream ms(*proc.socket);
                ms.send({MessageType::SHUTDOWN, 0, ""});
            }
        } catch (...) {
            // ignore socket errors during shutdown
        }

        try {
            int rc = proc.handle.wait();
            setState(name, PluginState::TERMINATED);
            if (rc != 0) {
                std::cerr << "[host] " << name << " exited with code " << rc << std::endl;
            }
        } catch (...) {
            // ignore wait errors
        }
    }
    processes_.clear();
}

Poco::Net::LocalSocket& PluginProcessManager::getSocket(const std::string& name) {
    return *processes_.at(name).socket;
}

ShmChannel& PluginProcessManager::getShmChannel(const std::string& name) {
    return *processes_.at(name).shm;
}

PluginState PluginProcessManager::getState(const std::string& name) const {
    return processes_.at(name).state;
}

bool PluginProcessManager::isRunning(const std::string& name) const {
    auto it = processes_.find(name);
    if (it == processes_.end()) return false;
    return it->second.state != PluginState::ERROR &&
           it->second.state != PluginState::TERMINATED;
}

void PluginProcessManager::setEventCallback(ProcessEventCallback cb) {
    eventCb_ = cb;
}

void PluginProcessManager::setState(const std::string& name, PluginState state,
                                     const std::string& error) {
    auto& proc = processes_[name];
    proc.state = state;
    if (!error.empty()) proc.lastError = error;
    if (eventCb_) {
        eventCb_(name, state, error);
    }
}

void PluginProcessManager::monitor(const std::string& name) {
    auto& proc = processes_[name];
    int exitCode = proc.handle.wait();
    if (exitCode != 0) {
        setState(name, PluginState::ERROR,
                 "exited with code " + std::to_string(exitCode));
    } else {
        setState(name, PluginState::TERMINATED);
    }
}

void PluginProcessManager::restart(const std::string& name) {
    auto it = processes_.find(name);
    if (it == processes_.end()) return;
    FilterDef filter{it->second.name, it->second.libPath, it->second.lastError};
    processes_.erase(it);
    std::this_thread::sleep_for(std::chrono::milliseconds(config_.restart_delay_ms));
    start(filter);
}
