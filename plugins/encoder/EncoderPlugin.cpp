#include "plugin/FilterPlugin.h"
#include "plugin/PluginVersion.h"
#include "common/Context.h"
#include <string>
#include <sstream>
#include <Poco/ClassLibrary.h>

extern "C" const PluginVersion PLUGIN_API_VERSION = {1, 0};
extern "C" const char* PLUGIN_NAME = "encoder";

extern "C" void POCO_LIBRARY_API pocoInitializeLibrary() {}
extern "C" void POCO_LIBRARY_API pocoUninitializeLibrary() {}

class EncoderPlugin : public FilterPlugin {
public:
    void initialize(const std::string& config) override { (void)config; }

    void process(Context& ctx) override {
        auto normalized = ctx.getBlob("normalized_data");
        auto analysis = ctx.getString("analysis_result");

        std::stringstream ss;
        ss << "{"
           << "\"normalized_size\": " << normalized.size() << ", "
           << "\"analysis\": \"" << analysis << "\""
           << "}";
        ctx.set("encoder_output", ss.str());
    }

    void finalize() override {}
    std::string className() const override { return "encoder"; }
};

POCO_BEGIN_MANIFEST(FilterPlugin)
    POCO_EXPORT_INTERFACE(EncoderPlugin, "encoder")
POCO_END_MANIFEST
