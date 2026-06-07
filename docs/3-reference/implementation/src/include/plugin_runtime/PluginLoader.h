#pragma once
#include <string>
#include <Poco/ClassLoader.h>

#include "plugin/FilterPlugin.h"
#include "plugin/PluginVersion.h"

struct LoadResult {
    bool success = false;
    std::string error;
    FilterPlugin* instance = nullptr;
    PluginVersion version{0, 0};
    std::string name;
};

class PluginLoader {
public:
    PluginLoader();
    ~PluginLoader();

    LoadResult load(const std::string& libPath);
    void unload();

    const LoadResult& result() const { return result_; }

private:
    Poco::ClassLoader<FilterPlugin> loader_;
    LoadResult result_;

    PluginVersion readVersion(const std::string& libPath);
    std::string readName(const std::string& libPath);
};
