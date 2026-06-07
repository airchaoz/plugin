#pragma once
#include <string>
#include <vector>
#include <memory>
#include <taskflow/taskflow.hpp>

#include "common/Context.h"
#include "host/PluginProcessManager.h"
#include "host/ShmProxy.h"
#include "host/GraphBuilder.h"

struct PipelineConfig {
    std::vector<FilterDef> filters;
    std::vector<std::pair<std::string, std::string>> edges;
    int numThreads = 4;
    ShmProxyConfig shmConfig;
    ProcessManagerConfig procConfig;
};

class PipelineContext {
public:
    PipelineContext();
    ~PipelineContext();

    bool loadConfig(const std::string& path);
    bool initialize();
    Context run(Context input);
    void shutdown();

    void setConfig(const PipelineConfig& config) { config_ = config; }

private:
    PipelineConfig config_;
    PluginProcessManager procMgr_;
    std::vector<std::unique_ptr<ShmProxy>> proxies_;
    GraphBuilder builder_;
    tf::Taskflow taskflow_;
    tf::Executor executor_;

    void buildGraph();
};
