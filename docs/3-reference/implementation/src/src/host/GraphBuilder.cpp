#include "host/GraphBuilder.h"
#include <unordered_map>

GraphBuilder::GraphBuilder() = default;

std::pair<tf::Task, tf::Task> GraphBuilder::build(
    tf::Taskflow& taskflow,
    const std::vector<FilterDef>& filters,
    const std::vector<std::pair<std::string, std::string>>& edges,
    std::shared_ptr<Context> ctx,
    std::vector<std::unique_ptr<ShmProxy>>& shmProxies) {

    shmProxies.clear();

    std::unordered_map<std::string, tf::Task> tasks;

    for (const auto& filter : filters) {
        auto& proxy = shmProxies.emplace_back(
            std::make_unique<ShmProxy>(filter.name,
                *reinterpret_cast<PluginProcessManager*>(nullptr),
                ShmProxyConfig{})
        );
        tasks[filter.name] = taskflow.emplace([p = proxy.get(), ctx]() {
            p->process(*ctx);
        }).name(filter.name);
    }

    for (const auto& [from, to] : edges) {
        tasks[from].precede(tasks[to]);
    }

    tf::Task source, sink;
    for (auto& [name, task] : tasks) {
        if (task.num_dependents() == 0) source = task;
        if (task.num_successors() == 0) sink = task;
    }

    return {source, sink};
}
