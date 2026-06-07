#include "host/GraphBuilder.h"
#include <unordered_map>

GraphBuilder::GraphBuilder() = default;

void GraphBuilder::build(
    tf::Taskflow& taskflow,
    const std::vector<FilterDef>& filters,
    const std::vector<std::pair<std::string, std::string>>& edges,
    std::shared_ptr<Context> ctx,
    std::vector<std::unique_ptr<ShmProxy>>& shmProxies,
    PluginProcessManager& procMgr) {

    shmProxies.clear();

    std::unordered_map<std::string, tf::Task> tasks;

    for (const auto& filter : filters) {
        auto proxy = std::make_unique<ShmProxy>(filter.name, procMgr);
        shmProxies.push_back(std::move(proxy));

        tasks[filter.name] = taskflow.emplace([p = shmProxies.back().get(), ctx]() {
            p->process(*ctx);
        }).name(filter.name);
    }

    for (const auto& [from, to] : edges) {
        auto itFrom = tasks.find(from);
        auto itTo = tasks.find(to);
        if (itFrom != tasks.end() && itTo != tasks.end()) {
            itFrom->second.precede(itTo->second);
        }
    }
}
