# Plugin 接口模块设计

> 源文档：`docs/MODULE-DESIGN.md` §5
> 完整实现见 `plugins/*/`

---

## 5.1 FilterPlugin — 插件基类

**文件：** `include/plugin/FilterPlugin.h`

**职责：** 所有插件必须实现的抽象接口。VTable 布局构成 ABI 的一部分。

```cpp
// include/plugin/FilterPlugin.h
#pragma once
#include <string>
#include <vector>
#include <cstdint>

// 前向声明 (插件 .so 使用自己的 Context 或与 host 共享的)
// 这里使用轻量类型以避免 ABI 膨胀
class Context;  // 定义在 common/Context.h

class FilterPlugin {
public:
    virtual ~FilterPlugin() = default;

    // 初始化
    // config: JSON 格式配置字符串
    virtual void initialize(const std::string& config) = 0;

    // 核心过滤逻辑
    // 从 ctx 读取输入数据，处理后写回
    virtual void process(Context& ctx) = 0;

    // 清理
    virtual void finalize() = 0;

    // 元信息 (可选)
    virtual std::vector<std::string> inputs() const  { return {}; }
    virtual std::vector<std::string> outputs() const { return {}; }

    // 插件类名 (给 ClassLoader 用)
    virtual std::string className() const = 0;
};
```

### ABI 稳定性保证

- 基类 `FilterPlugin` 的虚函数表布局一旦发布（major 版本），禁止修改
- 新增虚函数只能在 minor 版本末尾追加，且必须有默认实现
- 禁止删除或重排虚函数
- `major` 版本变更意味着 ABI 完全重构

---

## 5.2 PluginVersion — 版本类型

**文件：** `include/plugin/PluginVersion.h`

```cpp
#pragma once
#include <cstdint>

struct PluginVersion {
    uint32_t major;
    uint32_t minor;
};

inline bool compatible(const PluginVersion& host, const PluginVersion& plugin) {
    return host.major == plugin.major && host.minor >= plugin.minor;
}
```

---

## 5.3 PluginState — 状态枚举

**文件：** `include/plugin/PluginState.h`

```cpp
#pragma once
#include <cstdint>

enum class PluginState : uint8_t {
    CREATED     = 0,
    LOADED      = 1,
    INITIALIZED = 2,
    RUNNING     = 3,
    FINALIZED   = 4,
    TERMINATED  = 5,
    ERROR       = 6,
};
```

---

## 5.4 PluginFactory — 工厂宏

**文件：** `include/plugin/PluginFactory.h`

```cpp
#pragma once
#include <Poco/ClassLibrary.h>
#include "plugin/FilterPlugin.h"

// 声明插件类 (在 .h 中使用)
#define DECLARE_FILTER_PLUGIN(impl_class) \
    POCO_DECLARE_NAMED_API(FilterPlugin, impl_class, impl_class::kClassName)

// 实现插件工厂 (在 .cpp 中使用)
#define IMPLEMENT_FILTER_PLUGIN(impl_class) \
    POCO_IMPLEMENT_NAMED_API(FilterPlugin, impl_class, impl_class::kClassName)
```

---

## 5.5 插件 .so 结构说明

**文件：** `plugins/decoder/DecoderPlugin.cpp` 等

每个插件 `.so` 的基本结构：

1. **导出符号**：通过 `extern "C"` 导出 `PLUGIN_API_VERSION`（`PluginVersion` 类型）和 `PLUGIN_NAME`（字符串常量），用于 PluginLoader 的版本校验和名称识别。
2. **插件类**：继承 `FilterPlugin`，实现 `initialize()`、`process()`、`finalize()`、`className()` 四个纯虚方法。必须声明 `static constexpr const char* kClassName` 作为类标识符。
3. **工厂注册**：使用 `IMPLEMENT_FILTER_PLUGIN` 宏注册到 POCO ClassLoader 系统。

> 完整实现示例见 `plugins/decoder/DecoderPlugin.cpp`

---

## 层间引用

| 引用 | 说明 |
|------|------|
| 见 [MODULE-MAP.md](MODULE-MAP.md) | 模块依赖关系 |
| 见 [MODULE-runtime.md](MODULE-runtime.md) | PluginRuntime 和 PluginLoader 如何使用此接口 |
