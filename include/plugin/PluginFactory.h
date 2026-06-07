#pragma once
#include <Poco/ClassLibrary.h>
#include "plugin/FilterPlugin.h"

// Each plugin .so uses these macros to declare its manifest.
// Example:
//   POCO_BEGIN_MANIFEST(FilterPlugin)
//       POCO_EXPORT_INTERFACE(DecoderPlugin, "decoder")
//   POCO_END_MANIFEST
//
// The plugin must also export:
//   extern "C" { const PluginVersion PLUGIN_API_VERSION = {1, 0}; const char* PLUGIN_NAME = "decoder"; }
