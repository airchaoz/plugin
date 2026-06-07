#include "plugin_runtime/PluginRuntime.h"
#include <iostream>

std::string parseArg(int argc, char* argv[], const std::string& key, const std::string& def) {
    for (int i = 1; i < argc - 1; i++) {
        if (argv[i] == key) return argv[i + 1];
    }
    return def;
}

int parseArgInt(int argc, char* argv[], const std::string& key, int def) {
    auto s = parseArg(argc, argv, key, "");
    return s.empty() ? def : std::stoi(s);
}

int main(int argc, char* argv[]) {
    RuntimeConfig config;
    config.filterName = parseArg(argc, argv, "--name", "");
    config.libPath    = parseArg(argc, argv, "--lib", "");
    config.initConfig = parseArg(argc, argv, "--config", "{}");
    config.port       = parseArgInt(argc, argv, "--port", 20000);

    if (config.filterName.empty() || config.libPath.empty()) {
        std::cerr << "Usage: plugin_process --name <name> --lib <path> [--config <json>] --port <port>\n";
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
