#include "host/PluginProcessManager.h"
#include <iostream>
#include <thread>
#include <chrono>
#include <Poco/Process.h>
#include <Poco/Net/StreamSocket.h>

PluginProcessManager::PluginProcessManager(ProcessManagerConfig config)
    : config_(config), nextPort_(config.base_port) {}

PluginProcessManager::~PluginProcessManager() {
    shutdownAll();
}

Poco::Process::Args PluginProcessManager::buildArgs(const FilterDef& filter, int port) {
    Poco::Process::Args args;
    args.push_back("--name");
    args.push_back(filter.name);
    args.push_back("--lib");
    args.push_back(filter.libPath);
    args.push_back("--config");
    args.push_back(filter.config);
    args.push_back("--port");
    args.push_back(std::to_string(port));
    return args;
}

void PluginProcessManager::launch(const FilterDef& filter, int port) {
    auto args = buildArgs(filter, port);

    std::string procPath = "./build/src/plugin_runtime/plugin_process";
    auto handle = std::make_unique<Poco::ProcessHandle>(
        Poco::Process::launch(procPath, args));

    auto& proc = processes_[filter.name];
    proc.name = filter.name;
    proc.libPath = filter.libPath;
    proc.config = filter.config;
    proc.port = port;
    proc.handle = std::move(handle);
    proc.state = PluginState::CREATED;
    proc.lastError = "";

    proc.shm = std::make_unique<ShmChannel>(filter.name, true);

    setState(filter.name, PluginState::LOADED);
}

void PluginProcessManager::waitForConnect(const std::string& name, int port) {
    auto& proc = processes_[name];

    Poco::Net::SocketAddress addr("127.0.0.1", port);
    proc.socket = std::make_unique<Poco::Net::StreamSocket>();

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
        Poco::Process::requestTermination(proc.handle->id());
        throw std::runtime_error("connect timeout for " + name + " on port " + std::to_string(port));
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
    int port = nextPort_++;
    try {
        launch(filter, port);
        waitForConnect(filter.name, port);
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
        }

        try {
            if (proc.handle) {
                int rc = proc.handle->wait();
                setState(name, PluginState::TERMINATED);
                if (rc != 0) {
                    std::cerr << "[host] " << name << " exited with code " << rc << std::endl;
                }
            }
        } catch (...) {
        }
    }
    processes_.clear();
}

Poco::Net::StreamSocket& PluginProcessManager::getSocket(const std::string& name) {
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
