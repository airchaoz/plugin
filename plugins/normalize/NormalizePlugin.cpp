#include "plugin/FilterPlugin.h"
#include "plugin/PluginVersion.h"
#include "common/Context.h"
#include <string>
#include <Poco/ClassLibrary.h>

extern "C" const PluginVersion PLUGIN_API_VERSION = {1, 0};
extern "C" const char* PLUGIN_NAME = "normalize";

extern "C" void POCO_LIBRARY_API pocoInitializeLibrary() {}
extern "C" void POCO_LIBRARY_API pocoUninitializeLibrary() {}

class NormalizePlugin : public FilterPlugin {
public:
    void initialize(const std::string& config) override { (void)config; }

    void process(Context& ctx) override {
        auto input = ctx.getBlob("decoded_data");
        if (input.empty()) {
            ctx.setError("normalize", "no decoded_data");
            return;
        }
        ctx.set("normalized_data", input);
    }

    void finalize() override {}
    std::string className() const override { return "normalize"; }
};

POCO_BEGIN_MANIFEST(FilterPlugin)
    POCO_EXPORT_INTERFACE(NormalizePlugin, "normalize")
POCO_END_MANIFEST
