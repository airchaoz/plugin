#include "plugin_runtime/PluginLoader.h"
#include <Poco/ClassLoader.h>
#include <Poco/Exception.h>
#include <dlfcn.h>

PluginLoader::PluginLoader() = default;
PluginLoader::~PluginLoader() { unload(); }

PluginVersion PluginLoader::readVersion(const std::string& libPath) {
    void* handle = dlopen(libPath.c_str(), RTLD_LAZY | RTLD_LOCAL);
    if (!handle) return {0, 0};

    PluginVersion* ver = reinterpret_cast<PluginVersion*>(
        dlsym(handle, "PLUGIN_API_VERSION"));
    PluginVersion result = {0, 0};
    if (ver) {
        result = *ver;
    }
    dlclose(handle);
    return result;
}

std::string PluginLoader::readName(const std::string& libPath) {
    void* handle = dlopen(libPath.c_str(), RTLD_LAZY | RTLD_LOCAL);
    if (!handle) return "";

    char** name = reinterpret_cast<char**>(dlsym(handle, "PLUGIN_NAME"));
    std::string result;
    if (name && *name) {
        result = *name;
    }
    dlclose(handle);
    return result;
}

LoadResult PluginLoader::load(const std::string& libPath) {
    try {
        loader_.loadLibrary(libPath);
    } catch (const Poco::Exception& e) {
        return {false, "loadLibrary failed: " + std::string(e.what())};
    }

    PluginVersion ver = readVersion(libPath);
    if (ver.major == 0 && ver.minor == 0) {
        loader_.unloadLibrary(libPath);
        return {false, "PLUGIN_API_VERSION symbol not found"};
    }

    std::string name = readName(libPath);
    if (name.empty()) {
        loader_.unloadLibrary(libPath);
        return {false, "PLUGIN_NAME symbol not found"};
    }

    constexpr PluginVersion HOST_VERSION = {1, 0};
    if (!compatible(HOST_VERSION, ver)) {
        loader_.unloadLibrary(libPath);
        return {false, "version mismatch: host="
            + std::to_string(HOST_VERSION.major) + "."
            + std::to_string(HOST_VERSION.minor)
            + " plugin=" + std::to_string(ver.major) + "."
            + std::to_string(ver.minor)};
    }

    FilterPlugin* instance = nullptr;
    try {
        instance = loader_.create(libPath, name);
    } catch (const Poco::Exception& e) {
        loader_.unloadLibrary(libPath);
        return {false, "create failed: " + std::string(e.what())};
    }

    result_ = {true, "", instance, ver, name};
    return result_;
}

void PluginLoader::unload() {
    if (result_.instance) {
        loader_.destroy(result_.instance);
        result_.instance = nullptr;
    }
    if (result_.name.empty()) return;
    // We don't have direct access to the library path from the name,
    // so we rely on ClassLoader internal management
    result_ = LoadResult{};
}
