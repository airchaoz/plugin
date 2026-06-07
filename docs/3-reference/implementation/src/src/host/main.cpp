#include "host/PipelineContext.h"
#include <iostream>

std::string parseArg(int argc, char* argv[], const std::string& key, const std::string& def) {
    for (int i = 1; i < argc - 1; i++) {
        if (argv[i] == key) return argv[i + 1];
    }
    return def;
}

int main(int argc, char* argv[]) {
    std::string configPath = parseArg(argc, argv, "--config", "config/pipeline.json");
    std::string inputPath  = parseArg(argc, argv, "--input", "");

    PipelineContext pipeline;
    if (!pipeline.loadConfig(configPath)) {
        std::cerr << "Failed to load config: " << configPath << std::endl;
        return 1;
    }

    if (!pipeline.initialize()) {
        std::cerr << "Failed to initialize sub-processes" << std::endl;
        return 1;
    }

    Context input;
    if (!inputPath.empty()) {
        std::ifstream file(inputPath, std::ios::binary);
        if (file.is_open()) {
            std::vector<char> data((std::istreambuf_iterator<char>(file)),
                                    std::istreambuf_iterator<char>());
            input.set("input", data);
        }
    }

    input.set("source", "host_main");
    auto result = pipeline.run(std::move(input));

    auto output = result.getString("encoder_output");
    if (!output.empty()) {
        std::cout << "Result: " << output << std::endl;
    }

    if (result.keys().empty()) {
        std::cout << "No output produced. Check for errors." << std::endl;
    }

    pipeline.shutdown();
    return 0;
}
