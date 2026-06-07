#pragma once
#include <Poco/ClassLibrary.h>
#include "plugin/FilterPlugin.h"

#define DECLARE_FILTER_PLUGIN(impl_class) \
    POCO_DECLARE_NAMED_API(FilterPlugin, impl_class, impl_class::kClassName)

#define IMPLEMENT_FILTER_PLUGIN(impl_class) \
    POCO_IMPLEMENT_NAMED_API(FilterPlugin, impl_class, impl_class::kClassName)
