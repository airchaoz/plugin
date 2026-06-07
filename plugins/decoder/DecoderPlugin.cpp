#include "plugin/FilterPlugin.h"
#include "plugin/PluginVersion.h"
#include "common/Context.h"
#include <string>
#include <algorithm>
#include <Poco/ClassLibrary.h>

extern "C" const PluginVersion PLUGIN_API_VERSION = {1, 0};
extern "C" const char* PLUGIN_NAME = "decoder";

extern "C" void POCO_LIBRARY_API pocoInitializeLibrary() {}
extern "C" void POCO_LIBRARY_API pocoUninitializeLibrary() {}

class DecoderPlugin : public FilterPlugin {
public:
    void initialize(const std::string& config) override { (void)config; }

    void process(Context& ctx) override {
        auto input = ctx.getBlob("input");
        if (input.empty()) {
            ctx.setError("decoder", "no input data");
            return;
        }
        std::vector<char> decoded = input;
        std::reverse(decoded.begin(), decoded.end());
        ctx.set("decoded_data", decoded);
    }

    void finalize() override {}
    std::string className() const override { return "decoder"; }
};

POCO_BEGIN_MANIFEST(FilterPlugin)
    POCO_EXPORT_INTERFACE(DecoderPlugin, "decoder")
POCO_END_MANIFEST
