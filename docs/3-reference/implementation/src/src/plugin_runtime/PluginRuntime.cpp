#include "plugin_runtime/PluginRuntime.h"
#include "common/Context.h"
#include <iostream>
#include <Poco/Net/StreamSocket.h>
#include <Poco/File.h>

PluginRuntime::PluginRuntime(const RuntimeConfig& config)
    : config_(config)
    , serverSocket_(buildSocketPath()) {
}

PluginRuntime::~PluginRuntime() {
    if (plugin_) {
        plugin_->finalize();
    }
}

std::string PluginRuntime::buildSocketPath() const {
    return "/tmp/plugin_" + config_.filterName + ".sock";
}

bool PluginRuntime::setupIpc() {
    try {
        shm_ = std::make_unique<ShmChannel>(config_.filterName, false);
    } catch (const std::exception& e) {
        std::cerr << "SHM setup failed: " << e.what() << std::endl;
        return false;
    }

    try {
        clientSocket_ = std::make_unique<Poco::Net::LocalSocket>(
            serverSocket_.acceptConnection());
    } catch (const Poco::Exception& e) {
        std::cerr << "Socket accept failed: " << e.what() << std::endl;
        return false;
    }

    return true;
}

void PluginRuntime::executePlugin() {
    auto input = shm_->readInput();
    Context ctx = Context::deserialize(input);

    try {
        plugin_->process(ctx);
        auto output = ctx.serialize();
        shm_->writeOutput(output);
    } catch (const std::exception& e) {
        ctx.setError(config_.filterName, std::string("exception: ") + e.what());
        auto output = ctx.serialize();
        shm_->writeOutput(output);
        throw;
    } catch (...) {
        ctx.setError(config_.filterName, "unknown non-C++ exception");
        auto output = ctx.serialize();
        shm_->writeOutput(output);
        throw;
    }
}

void PluginRuntime::handleMessage(const Message& msg) {
    switch (msg.type) {
    case MessageType::EXEC:
        executePlugin();
        break;
    case MessageType::SHUTDOWN:
        running_ = false;
        break;
    default:
        break;
    }
}

void PluginRuntime::run() {
    if (!setupIpc()) {
        std::cerr << "IPC setup failed, exiting" << std::endl;
        return;
    }

    MessageStream ms(*clientSocket_);

    loader_ = std::make_unique<PluginLoader>();
    auto loadResult = loader_->load(config_.libPath);
    if (!loadResult.success) {
        Message errMsg;
        errMsg.type = MessageType::ERROR;
        errMsg.seq = 0;
        errMsg.payload = loadResult.error;
        ms.send(errMsg);
        return;
    }
    plugin_ = loadResult.instance;

    auto initMsg = ms.receive();
    if (initMsg.type == MessageType::INIT) {
        try {
            plugin_->initialize(initMsg.payload);
            ms.send({MessageType::DONE, initMsg.seq, ""});
        } catch (const std::exception& e) {
            ms.send({MessageType::ERROR, initMsg.seq, std::string(e.what())});
            return;
        }
    }

    while (running_) {
        Message msg;
        if (!ms.tryReceive(msg, 1000)) {
            continue;
        }

        try {
            handleMessage(msg);
            if (msg.type == MessageType::EXEC) {
                ms.send({MessageType::DONE, msg.seq, ""});
            }
        } catch (const std::exception& e) {
            ms.send({MessageType::ERROR, msg.seq, std::string(e.what())});
        }
    }

    plugin_->finalize();
    loader_->unload();
}

void PluginRuntime::stop() {
    running_ = false;
}
