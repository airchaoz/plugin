# PluginPipeline — 多子进程隔离的插件系统 Demo

基于 **CMake + Conan + POCO + Taskflow** 构建的数据处理管道插件系统。
每个 filter 类型运行在独立的子进程中，通过共享内存传输数据、TCP 传输控制消息，由 Taskflow 进行 DAG 编排调度。

## 架构概览

```
┌─ Host Process (Taskflow Orchestrator) ──────────────────────────┐
│  ┌──────────┐   ┌──────────┐   ┌──────────┐                    │
│  │ ShmProxy  │   │ ShmProxy  │   │ ShmProxy  │                   │
│  │(decoder)  │   │(normalize)│   │(encoder)  │                   │
│  └─────┬─────┘   └─────┬────┘   └─────┬────┘                   │
│        │               │              │                          │
│        │     ┌─────────┘              │                          │
│        │     │     ┌──────────────────┘                          │
│        ▼     ▼     ▼                                             │
│  ┌──────────────────────────────────────────────────┐           │
│  │  PluginProcessManager                            │           │
│  │  ┌────────────┐ ┌────────────┐ ┌────────────┐    │           │
│  │  │ decoder    │ │ normalize  │ │ encoder    │    │           │
│  │  │ PID 1234   │ │ PID 1235   │ │ PID 1236   │    │           │
│  │  │ TCP:20000  │ │ TCP:20001  │ │ TCP:20002  │    │           │
│  │  │ SHM:/shm1  │ │ SHM:/shm2  │ │ SHM:/shm3  │    │           │
│  │  └────────────┘ └────────────┘ └────────────┘    │           │
│  └──────────────────────────────────────────────────┘           │
└──────────────────────────┬───────────────────────────────────────┘
                           │ Poco::Process::launch()
              ┌────────────┼────────────┐
              ▼            ▼            ▼
     ┌────────────┐ ┌────────────┐ ┌────────────┐
     │plugin_proc │ │plugin_proc │ │plugin_proc │
     │(decoder.so)│ │(norm.so)   │ │(encoder.so)│
     └────────────┘ └────────────┘ └────────────┘
```

### 核心特性

| 特性 | 实现方式 |
|------|---------|
| **进程隔离** | 每个 filter 独立子进程，崩溃互不影响 |
| **物理并行** | Taskflow 并行节点 → OS 级多进程并行 |
| **数据通道** | 共享内存（Poco::SharedMemory）传输大数据 |
| **控制通道** | TCP 127.0.0.1 传输控制消息并兼任同步信号 |
| **DAG 编排** | Taskflow 描述 filter 依赖关系，自动并行调度 |

## 项目结构

```
plugin/
├── CMakeLists.txt                 # 顶层构建
├── conanfile.txt                  # Conan 依赖 (poco, taskflow)
├── config/pipeline.json           # 管道配置
├── include/
│   ├── common/                    # 共享模块
│   │   ├── Context.h              # 数据上下文（序列化/反序列化）
│   │   ├── Message.h              # UDS/TCP 消息协议
│   │   ├── ShmChannel.h           # 共享内存通道封装
│   │   └── ErrorCode.h            # 错误码枚举
│   ├── host/                      # Host 编排端
│   │   ├── PluginProcessManager.h # 子进程池管理器
│   │   ├── ShmProxy.h             # Taskflow 节点代理
│   │   ├── GraphBuilder.h         # DAG 图构建器
│   │   └── PipelineContext.h      # 管道编排入口
│   ├── plugin/                    # 插件接口 (.so ABI)
│   │   ├── FilterPlugin.h         # 插件基类
│   │   ├── PluginVersion.h        # 版本声明与兼容性校验
│   │   ├── PluginState.h          # 状态枚举
│   │   └── PluginFactory.h        # 工厂宏
│   └── plugin_runtime/            # 子进程运行时
│       ├── PluginLoader.h         # POCO ClassLoader 封装
│       └── PluginRuntime.h        # 子进程主循环
├── src/
│   ├── common/                    # 共享模块实现
│   ├── host/                      # Host 端实现
│   └── plugin_runtime/            # 子进程实现
├── plugins/                       # 示例插件（.so）
│   ├── decoder/                   # 解码过滤器
│   ├── normalize/                 # 归一化过滤器
│   ├── analyze/                   # 分析过滤器
│   └── encoder/                   # 编码过滤器
├── tests/                         # 单元测试
└── docs/                          # 设计文档
```

## 快速开始

### 依赖

- CMake ≥ 3.22
- GCC ≥ 9.4 (C++17)
- Python 3 (for Conan)
- Conan ≥ 2.0

### 构建与运行

```bash
# 1. 安装 Conan 依赖
conan install . --output-folder=build --build=missing -s compiler.cppstd=gnu17

# 2. 配置 CMake
cmake -B build -S . -DCMAKE_TOOLCHAIN_FILE=build/conan_toolchain.cmake

# 3. 构建
cmake --build build -j$(nproc)

# 4. 运行管道
./build/src/host/host --config config/pipeline.json

# 预期输出：
# Result: {"normalized_size": 15, "analysis": "analysis: 15 bytes"}

# 5. 运行测试
ctest --test-dir build
```

### 管道配置

`config/pipeline.json` 定义 filter 节点和 DAG 依赖：

```json
{
  "filters": [
    {"name": "decoder",   "lib": "./build/plugins/libdecoder.so",   "config": {"type": "base64"}},
    {"name": "normalize", "lib": "./build/plugins/libnormalize.so", "config": {"scale": 1.0}},
    {"name": "analyze",   "lib": "./build/plugins/libanalyze.so",   "config": {}},
    {"name": "encoder",   "lib": "./build/plugins/libencoder.so",   "config": {"format": "json"}}
  ],
  "edges": [
    {"from": "decoder",   "to": "normalize"},
    {"from": "decoder",   "to": "analyze"},
    {"from": "normalize", "to": "encoder"},
    {"from": "analyze",   "to": "encoder"}
  ],
  "numThreads": 4
}
```

上述配置对应的 DAG：

```
           ┌── normalize ──┐
decoder ───┤               ├── encoder
           └── analyze  ───┘
```

normalize 和 analyze 在各自子进程中**物理并行**执行。

## 数据流

```
Host                              Plugin Process
───                               ──────────────
  │                                      │
  │ ShmProxy::process(name):
  │   ├── serialize Context → SHM
  │   ├── send("EXEC") via TCP ──────────►  recv() 阻塞等待
  │   │                                    ├── readInput from SHM
  │   │                                    ├── plugin.process(ctx)
  │   │                                    └── writeOutput to SHM
  │   ◄──── send("DONE") via TCP ──────────
  │   └── readOutput from SHM → merge ctx
  │
  │ [Taskflow 自动调度并行节点]
```

## 开发指南

### 编写插件

1. 继承 `FilterPlugin`
2. 实现 `initialize()`、`process(Context&)`、`finalize()`
3. 导出 `PLUGIN_API_VERSION` 和 `PLUGIN_NAME` 符号
4. 注册 manifest

```cpp
#include <plugin/FilterPlugin.h>
#include <plugin/PluginVersion.h>

extern "C" const PluginVersion PLUGIN_API_VERSION = {1, 0};
extern "C" const char* PLUGIN_NAME = "myfilter";

class MyFilter : public FilterPlugin {
    void initialize(const std::string& config) override { }
    void process(Context& ctx) override {
        auto input = ctx.getBlob("input");
        // ... processing ...
        ctx.set("output_key", result);
    }
    void finalize() override { }
    std::string className() const override { return "myfilter"; }
};

POCO_BEGIN_MANIFEST(FilterPlugin)
    POCO_EXPORT_INTERFACE(MyFilter, "myfilter")
POCO_END_MANIFEST
```

添加 CMakeLists.txt：

```cmake
add_library(myfilter SHARED MyFilter.cpp)
target_include_directories(myfilter PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(myfilter Poco::Foundation)
set_target_properties(myfilter PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins")
```

## 技术栈

| 组件 | 用途 | 版本 |
|------|------|------|
| [POCO C++](https://pocoproject.org/) | 进程管理、SharedMemory、Socket、JSON、ClassLoader | 1.13.3 |
| [Taskflow](https://taskflow.github.io/) | DAG 编排与并行调度 | 3.7.0 |
| [Conan](https://conan.io/) | C++ 包管理 | ≥ 2.0 |
| CMake | 构建系统 | ≥ 3.22 |

## 设计文档

- [系统总体设计](docs/PLUGIN-SYSTEM-DESIGN.md)
- [模块详细设计](docs/MODULE-DESIGN.md)
- [实施计划](docs/IMPLEMENTATION-PLAN.md)

## License

MIT
