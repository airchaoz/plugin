#include "host/PipelineContext.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <Poco/JSON/Parser.h>
#include <Poco/JSON/Object.h>
#include <Poco/Dynamic/Var.h>

PipelineContext::PipelineContext()
    : procMgr_(ProcessManagerConfig{})
    , executor_(config_.numThreads) {}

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

        // Parse filters
        auto filtersArr = obj->getArray("filters");
        for (size_t i = 0; i < filtersArr->size(); i++) {
            auto fObj = filtersArr->getObject(i);
            FilterDef fd;
            fd.name = fObj->getValue<std::string>("name");
            fd.libPath = fObj->getValue<std::string>("lib");
            auto configVal = fObj->get("config");
            std::stringstream configSS;
            configVal.stringify(configSS);
            fd.config = configSS.str();
            config_.filters.push_back(fd);
        }

        // Parse edges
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
    procMgr_ = PluginProcessManager(config_.procConfig);
    executor_ = tf::Executor(config_.numThreads);

    try {
        procMgr_.startAll(config_.filters);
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
                   sharedCtx, proxies_);
}

Context PipelineContext::run(Context input) {
    buildGraph();

    auto ctx = std::make_shared<Context>(std::move(input));
    auto inputCtx = ctx;

    executor_.run(taskflow_, [ctx](){}).wait();

    return *ctx;
}

void PipelineContext::shutdown() {
    executor_.wait_for_all();
    procMgr_.shutdownAll();
}
