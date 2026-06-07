#pragma once
#include <string>
#include <vector>
#include <memory>
#include <taskflow/taskflow.hpp>

#include "common/Context.h"
#include "host/ShmProxy.h"
#include "host/PluginProcessManager.h"

class GraphBuilder {
public:
    GraphBuilder();

    void build(
        tf::Taskflow& taskflow,
        const std::vector<FilterDef>& filters,
        const std::vector<std::pair<std::string, std::string>>& edges,
        std::shared_ptr<Context> ctx,
        std::vector<std::unique_ptr<ShmProxy>>& shmProxies,
        PluginProcessManager& procMgr);
};
