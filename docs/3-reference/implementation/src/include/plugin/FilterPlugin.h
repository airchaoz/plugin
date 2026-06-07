#pragma once
#include <string>
#include <vector>
#include <cstdint>

class Context;

class FilterPlugin {
public:
    virtual ~FilterPlugin() = default;

    virtual void initialize(const std::string& config) = 0;
    virtual void process(Context& ctx) = 0;
    virtual void finalize() = 0;

    virtual std::vector<std::string> inputs() const  { return {}; }
    virtual std::vector<std::string> outputs() const { return {}; }
    virtual std::string className() const = 0;
};
