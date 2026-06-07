#include "host/PipelineContext.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <Poco/JSON/Parser.h>
#include <Poco/JSON/Object.h>
#include <Poco/JSON/Stringifier.h>
#include <Poco/Dynamic/Var.h>

PipelineContext::PipelineContext() = default;

PipelineContext::~PipelineContext() {
    shutdown();
}

bool PipelineContext::loadConfig(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        std::cerr << "Failed to open config: " << path << std::endl;
        return false;
    }

    std::stringstream ss;
    ss << file.rdbuf();

    try {
        Poco::JSON::Parser parser;
        auto result = parser.parse(ss.str());
        auto obj = result.extract<Poco::JSON::Object::Ptr>();

        auto filtersArr = obj->getArray("filters");
        for (size_t i = 0; i < filtersArr->size(); i++) {
            auto fObj = filtersArr->getObject(i);
            FilterDef fd;
            fd.name = fObj->getValue<std::string>("name");
            fd.libPath = fObj->getValue<std::string>("lib");
            auto configObj = fObj->getObject("config");
            std::stringstream configSS;
            configObj->stringify(configSS);
            fd.config = configSS.str();
            config_.filters.push_back(fd);
        }

        auto edgesArr = obj->getArray("edges");
        for (size_t i = 0; i < edgesArr->size(); i++) {
            auto eObj = edgesArr->getObject(i);
            config_.edges.emplace_back(
                eObj->getValue<std::string>("from"),
                eObj->getValue<std::string>("to")
            );
        }

        if (obj->has("numThreads")) {
            config_.numThreads = obj->getValue<int>("numThreads");
        }
    } catch (const Poco::Exception& e) {
        std::cerr << "Config parse error: " << e.what() << std::endl;
        return false;
    }

    return true;
}

bool PipelineContext::initialize() {
    procMgr_ = std::make_unique<PluginProcessManager>(config_.procConfig);
    executor_ = std::make_unique<tf::Executor>(config_.numThreads);

    try {
        procMgr_->startAll(config_.filters);
    } catch (const std::exception& e) {
        std::cerr << "Failed to start processes: " << e.what() << std::endl;
        return false;
    }

    return true;
}

void PipelineContext::buildGraph() {
    taskflow_.clear();
    proxies_.clear();

    auto sharedCtx = std::make_shared<Context>();

    builder_.build(taskflow_, config_.filters, config_.edges,
                   sharedCtx, proxies_, *procMgr_);
}

Context PipelineContext::run(Context input) {
    taskflow_.clear();
    proxies_.clear();

    auto ctx = std::make_shared<Context>(std::move(input));

    builder_.build(taskflow_, config_.filters, config_.edges,
                   ctx, proxies_, *procMgr_);

    executor_->run(taskflow_, [ctx](){}).wait();

    return *ctx;
}

void PipelineContext::shutdown() {
    if (executor_) {
        executor_->wait_for_all();
        executor_.reset();
    }
    if (procMgr_) {
        procMgr_->shutdownAll();
        procMgr_.reset();
    }
}
