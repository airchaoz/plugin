#include "plugin_runtime/PluginRuntime.h"
#include <iostream>

std::string parseArg(int argc, char* argv[], const std::string& key, const std::string& def) {
    for (int i = 1; i < argc - 1; i++) {
        if (argv[i] == key) return argv[i + 1];
    }
    return def;
}

int main(int argc, char* argv[]) {
    RuntimeConfig config;
    config.filterName = parseArg(argc, argv, "--name", "");
    config.libPath    = parseArg(argc, argv, "--lib", "");
    config.initConfig = parseArg(argc, argv, "--config", "{}");

    if (config.filterName.empty() || config.libPath.empty()) {
        std::cerr << "Usage: plugin_process --name <name> --lib <path> [--config <json>]\n";
        return 1;
    }

    try {
        PluginRuntime runtime(config);
        runtime.run();
    } catch (const std::exception& e) {
        std::cerr << "[plugin:" << config.filterName << "] fatal: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
