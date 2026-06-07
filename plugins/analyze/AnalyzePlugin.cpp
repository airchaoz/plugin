#include "plugin/FilterPlugin.h"
#include "plugin/PluginVersion.h"
#include "common/Context.h"
#include <string>
#include <sstream>
#include <Poco/ClassLibrary.h>

extern "C" const PluginVersion PLUGIN_API_VERSION = {1, 0};
extern "C" const char* PLUGIN_NAME = "analyze";

extern "C" void POCO_LIBRARY_API pocoInitializeLibrary() {}
extern "C" void POCO_LIBRARY_API pocoUninitializeLibrary() {}

class AnalyzePlugin : public FilterPlugin {
public:
    void initialize(const std::string& config) override { (void)config; }

    void process(Context& ctx) override {
        auto input = ctx.getBlob("decoded_data");
        if (input.empty()) {
            ctx.setError("analyze", "no decoded_data");
            return;
        }
        std::stringstream ss;
        ss << "analysis: " << input.size() << " bytes";
        ctx.set("analysis_result", ss.str());
    }

    void finalize() override {}
    std::string className() const override { return "analyze"; }
};

POCO_BEGIN_MANIFEST(FilterPlugin)
    POCO_EXPORT_INTERFACE(AnalyzePlugin, "analyze")
POCO_END_MANIFEST
