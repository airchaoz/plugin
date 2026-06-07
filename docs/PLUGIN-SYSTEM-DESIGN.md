# Plugin System Design — 数据处理管道插件系统

> 日期：2026-06-07
> 目标：基于 CMake + Conan + POCO + Taskflow 构建多子进程隔离的插件系统 Demo

---

## 1. 概述

本系统实现一个**数据处理管道**（Data Processing Pipeline），核心设计目标是：

- **接口兼容性**：插件接口版本化，宿主校验 major/minor 版本
- **动态库加载**：POCO ClassLoader 加载 `.so` 插件
- **生命周期管理**：插件实例具有明确的 LOADED → INITIALIZED → RUNNING → FINALIZED 状态机
- **进程隔离**：每个插件类型运行在专属子进程中，互不干扰
- **物理并行**：Taskflow 的并行节点映射到多子进程的 OS 级并行
- **进程间通讯**：共享内存（海量数据） + Unix Domain Socket（控制消息）双通道
- **异常隔离**：任一插件进程崩溃不影响宿主和其他插件进程
- **DAG 编排**：Taskflow 描述过滤节点间依赖关系，自动并行调度

### 核心矛盾解决

| 问题 | 原方案（单子进程） | 现方案（多子进程池） |
|------|-------------------|-------------------|
| Taskflow 并行 vs 单进程串行 | 图中并行节点实际串行 | 每个 filter 独立进程，物理并行 |
| 故障隔离粒度 | 一个插件崩溃→全部挂 | 一个插件崩溃→仅该 filter 失败 |
| 资源竞争 | 共享地址空间，相互影响 | 独立地址空间，OS 隔离 |
| 内存开销 | 一个进程加载所有 .so | 每个进程只加载一个 .so，总量相近 |

---

## 2. 系统架构

### 2.1 进程模型

```
┌──────────────────────────────────────────────────────────────────┐
│  Host Process                                                    │
│  (Taskflow Orchestrator)                                         │
│                                                                  │
│  ┌────────────────────────────────────────────────────────────┐  │
│  │  Taskflow Graph                                             │  │
│  │  ┌──────────┐   ┌──────────┐   ┌──────────┐               │  │
│  │  │ ShmProxy  │   │ ShmProxy  │   │ ShmProxy  │              │  │
│  │  │(decoder)  │   │(normalize)│   │(encoder)  │              │  │
│  │  └─────┬─────┘   └─────┬────┘   └─────┬────┘              │  │
│  │        │               │              │                     │  │
│  │        │     ┌─────────┘              │                     │  │
│  │        │     │     ┌──────────────────┘                     │  │
│  │        ▼     ▼     ▼                                        │  │
│  │  ┌──────────────────────────────────────────────────┐      │  │
│  │  │  PluginProcessManager                            │      │  │
│  │  │  ┌────────────┐ ┌────────────┐ ┌────────────┐   │      │  │
│  │  │  │ decoder    │ │ normalize  │ │ encoder    │   │      │  │
│  │  │  │ (PID 1234) │ │ (PID 1235) │ │ (PID 1236) │   │      │  │
│  │  │  │ Socket: A  │ │ Socket: B   │ │ Socket: C  │   │      │  │
│  │  │  │ SHM: /shm1 │ │ SHM: /shm2  │ │ SHM: /shm3 │   │      │  │
│  │  │  └────────────┘ └────────────┘ └────────────┘   │      │  │
│  │  └──────────────────────────────────────────────────┘      │  │
│  └────────────────────────────────────────────────────────────┘  │
│              │                │                │                  │
│        Poco::Process::launch()       │
│              │                │                │                  │
└──────────────┼────────────────┼────────────────┼──────────────────┘
               │                │                │
    ┌──────────┘                │                └──────────┐
    ▼                          ▼                          ▼
┌─────────────────┐  ┌─────────────────┐  ┌─────────────────┐
│Plugin Process   │  │Plugin Process   │  │Plugin Process   │
│(decoder)        │  │(normalize)      │  │(encoder)        │
│                 │  │                 │  │                 │
│┌──────────────┐ │  │┌──────────────┐ │  │┌──────────────┐ │
││ PluginRuntime│ │  ││ PluginRuntime│ │  ││ PluginRuntime│ │
││ ┌──────────┐ │ │  ││ ┌──────────┐ │ │  ││ ┌──────────┐ │ │
││ │decoder.so│ │ │  ││ │norm.so   │ │ │  ││ │encoder.so│ │ │
││ └──────────┘ │ │  ││ └──────────┘ │ │  ││ └──────────┘ │ │
│└──────────────┘ │  │└──────────────┘ │  │└──────────────┘ │
└─────────────────┘  └─────────────────┘  └─────────────────┘
```

### 2.2 资源命名约定

每个 filter 进程独占一套 IPC 资源，命名规则统一：

| 资源 | 命名模式 | 示例 |
|------|---------|------|
| 共享内存 | `/plugin_{name}_shm` | `/plugin_decoder_shm` |
| Local Socket | `/tmp/plugin_{name}.sock` | `/tmp/plugin_decoder.sock` |

### 2.3 数据流时序

```
Host Process                    Plugin Process (decoder)
────────────                    ─────────────────────────
  │                                    │
  │ [Taskflow "decoder" Node 触发]      │
  │                                   │
  │ ShmProxy::process(decoder):
  │   ├── 写输入到 SHM /plugin_decoder_shm
  │   └── send("exec") via UDS         │
  │ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─►
  │                                    │── recv() 阻塞 → 收到 "exec"
  │                                    │── 从 SHM 读取输入
  │                                    │── decoder.process(ctx)
  │                                    │── 写结果到 SHM
  │                                    │── send("done") via UDS
  │ ◄ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─
  │   └── recv() 收到 "done" = 同步完成
  │       从 SHM 读取输出
  │
  │ [Taskflow "normalize" 与 "analyze" 并行触发]
  │ ─ ─ ─ ─ ─ ─ ─ ─ ─ ─  ─ ─ ─ ─ ─ ─ ─
  │           normalize 进程          analyze 进程
  │           (物理并行执行)
```

### 2.4 组件职责

| 组件 | 属主 | 数量 | 职责 |
|------|------|------|------|
| `ShmProxy` | Host | 每 filter 一个 | Taskflow 节点，封装一次 SHM 读写 + 消息收发 |
| `PluginProcessManager` | Host | 全局唯一 | 管理所有子进程生命周期（启动、监控、重启、终止） |
| `PluginRuntime` | 各子进程 | 每 filter 一个 | 消息循环：监听 socket → 加载 `.so` → 调用 filter → 返回结果 |
| `FilterPlugin` | `.so` 内 | 每 .so 一个 | 插件基类，提供 `initialize/process/finalize` 接口 |

---

## 3. 接口兼容性设计

### 3.1 插件版本声明

每个 `.so` 必须通过 `extern "C"` 导出以下符号：

```cpp
// include/plugin/PluginVersion.h
#pragma once
#include <cstdint>

struct PluginVersion {
    uint32_t major;  // ABI 不兼容变更 → 递增
    uint32_t minor;  // 向后兼容扩展 → 递增
};

// 比较
inline bool compatible(const PluginVersion& host, const PluginVersion& plugin) {
    return host.major == plugin.major && host.minor >= plugin.minor;
}
```

### 3.2 导出符号约定

```cpp
// 每个插件 .so 必须导出:
extern "C" {
    const PluginVersion PLUGIN_API_VERSION = {1, 0};
    const char* PLUGIN_NAME = "filter_decoder";
}
```

### 3.3 版本校验流程

```
PluginRuntime::loadPlugin("libdecoder.so")
  │
  ├── ClassLoader::load() → 加载动态库
  │
  ├── 读取 PLUGIN_API_VERSION 符号
  │     ├── 符号不存在 → 拒绝加载, 上报错误
  │     └── 存在 → 校验 compatible(host_version, plugin_version)
  │           ├── 不兼容 → 拒绝加载, 上报错误
  │           └── 兼容 → 继续
  │
  ├── 读取 PLUGIN_NAME 符号
  │     └── 校验是否与预期名称匹配
  │
  └── ClassLoader::create() → 创建插件实例
      └── 失败 → 上报错误给 Host
```

---

## 4. 动态库加载机制

### 4.1 POCO ClassLoader 封装

```cpp
class PluginLoader {
public:
    // 加载单个 .so, 返回插件实例
    FilterPlugin* load(const std::string& libPath);
    void unload();

private:
    Poco::ClassLoader<FilterPlugin> loader_;
    FilterPlugin* instance_ = nullptr;
};
```

与旧方案不同，每个子进程只加载**一个** `.so`，`PluginLoader` 无需维护注册表。

### 4.2 子进程启动参数

```
# Host 为每个 filter 启动一个子进程
./bin/plugin_process \
    --name decoder \
    --lib plugins/libdecoder.so \
    --config '{"type":"base64"}'
```

- `--name`: filter 标识符，决定 IPC 资源命名
- `--lib`: 要加载的 `.so` 路径
- `--config`: 初始化配置 JSON

### 4.3 插件工厂宏

```cpp
// include/plugin/PluginFactory.h
#define POCO_DECLARE_PLUGIN(impl_class, name) \
    POCO_DECLARE_NAMED_API(FilterPlugin, impl_class, name)

#define POCO_IMPLEMENT_PLUGIN(impl_class, name) \
    POCO_IMPLEMENT_NAMED_API(FilterPlugin, impl_class, name)
```

---

## 5. 插件生命周期管理

### 5.1 状态机

```
                      子进程启动 → loadPlugin()
    CREATED ─────────────────────────────────────────► LOADED
      │                                                    │
      │  version check fail                                │  initialize()
      │     or create fail                                 │
      ▼                                                    ▼
    ERROR ◄─────────────── exception ────────────────► INITIALIZED
      ▲                                                    │
      │  exception                                        │  process()
      │  or crash                                         │
      │                                                    ▼
      │                                               RUNNING
      │                                                    │
      │  finalize() / shutdown                             │  finalize()
      │                                                    │
      └────────────────────── ◄────────────────────────────▼
                                                       FINALIZED
                                                           │
                                                           │  子进程退出
                                                           ▼
                                                       TERMINATED
```

### 5.2 状态定义

```cpp
enum class PluginState : uint8_t {
    CREATED,     // 子进程已启动, .so 尚未加载
    LOADED,      // .so 加载完毕，实例已创建
    INITIALIZED, // initialize() 调用成功
    RUNNING,     // process() 可被调用
    FINALIZED,   // finalize() 已调用
    TERMINATED,  // 子进程已退出
    ERROR        // 任意阶段异常或进程崩溃
};

// Host 端维护每个子进程的状态
struct FilterProcess {
    std::string name;
    std::string libPath;
    Poco::ProcessHandle handle;
    PluginState state;
    std::string lastError;
    // IPC 资源 (UDS 同时承担消息与同步职责)
    std::unique_ptr<Poco::SharedMemory> shm;
    std::unique_ptr<Poco::Net::LocalSocket> socket;
};
```

### 5.3 生命周期方法

```cpp
class FilterPlugin {
public:
    virtual ~FilterPlugin() = default;

    /// 初始化：分配资源，加载配置
    /// @param config JSON 格式的配置字符串
    virtual void initialize(const std::string& config) = 0;

    /// 核心过滤逻辑
    /// @param ctx 数据上下文，从 SHM 反序列化后的数据载体
    virtual void process(Context& ctx) = 0;

    /// 清理：释放资源
    virtual void finalize() = 0;

    /// 可选：输入/输出声明（用于调试和校验）
    virtual std::vector<std::string> inputs() const  { return {}; }
    virtual std::vector<std::string> outputs() const { return {}; }
};
```

---

## 6. 进程间通讯

### 6.1 双通道设计

| 通道 | 用途 | POCO 组件 | 特点 |
|------|------|-----------|------|
| **Shared Memory** | 海量数据交换 | `Poco::SharedMemory` | mmap 映射，零拷贝，每 filter 独占 |
| **Local Socket** | 控制指令/状态上报 | `Poco::Net::LocalSocket` | Unix Domain Socket，可靠有序，每 filter 独占 |

每个 filter 拥有**独占的** SHM + Socket，无需消息路由。

### 6.2 共享内存布局

```
Shared Memory Region Layout (per filter):

┌─────────────────────────────────────────────────┐
│  Header Block (固定大小 256 字节)                │
│  ├── magic:      0x504C5547 ("PLUG")            │
│  ├── version:    SHM 布局版本号                   │
│  ├── data_in_offset:    输入数据偏移             │
│  ├── data_in_size:      输入数据大小              │
│  ├── data_out_offset:   输出数据偏移             │
│  ├── data_out_size:     输出数据大小              │
│  ├── status:     "ready" / "processing" / "done" │
│  └── reserved:   填充到 224 字节                 │
├─────────────────────────────────────────────────┤
│  Data Block (动态大小，由 SHM 总大小决定)         │
│  ├── Data In  (input_data_offset ~ input_size)  │
│  └── Data Out (output_data_offset ~ output_size)│
└─────────────────────────────────────────────────┘
```

```cpp
// SharedMemory 操作封装
struct ShmHeader {
    uint32_t magic;          // 魔数校验
    uint32_t version;        // 布局版本
    uint64_t data_in_offset; // 输入数据起始偏移
    uint64_t data_in_size;   // 输入数据字节数
    uint64_t data_out_offset;// 输出数据起始偏移
    uint64_t data_out_size;  // 输出数据字节数
    uint32_t status;         // 当前状态标志
    char     reserved[224];  // 保留
};
static_assert(sizeof(ShmHeader) == 256);
```

### 6.3 控制消息协议（Local Socket）

基于 `Poco::Net::LocalSocket` 的简单文本协议：

```
消息格式 (JSON):
{
  "type":    "init" | "exec" | "done" | "error" | "shutdown",
  "seq":     序列号,
  "payload": { ... }
}

交互序列 (以 decoder 为例):

  ── 初始化阶段 ──
  Host → Plugin:  {"type":"init", "seq":1, "payload":{"type":"base64"}}
  Plugin → Host:  {"type":"done", "seq":1}

  ── 执行阶段 (每次 process 调用) ──
  Host → Plugin:  {"type":"exec", "seq":2}
  Plugin → Host:  {"type":"done", "seq":2}     ← 成功
  或
  Plugin → Host:  {"type":"error","seq":2,"payload":{"msg":"..."}}  ← 异常

  ── 终止 ──
  Host → Plugin:  {"type":"shutdown"}
  Plugin 进程退出
```

注意：消息中**不再需要 `filter` 字段**，因为一个 socket 连接只对应一个 filter。

### 6.4 同步机制：UDS 兼任消息通道与同步原语

UDS 的 `recv()` 本身是阻塞调用，天然具备同步语义。无需独立的 NamedEvent。

```
Host 端:
  1. shmWrite(data)          → 数据就绪
  2. send("exec")            → 发送指令 + 隐式同步信号
  3. recv() 阻塞等待           ← Plugin 处理完毕
  4. shmRead(result)

Plugin 端:
  1. recv() 阻塞等待         ← 收到 "exec" = 数据就绪 + 指令到达
  2. shmRead(input)
  3. process()
  4. shmWrite(output)
  5. send("done")            → 回复 + 隐式同步信号
```

```cpp
// Host 端 (ShmProxy)
void ShmProxy::process(Context& ctx) {
    // 1. 序列化 Context 到 SHM
    serializeToShm(ctx, shm_);

    // 2. 发送 exec 指令并通过 UDS poll 等待响应 (带超时)
    sendMessage(socket_, R"({"type":"exec","seq":)" + std::to_string(++seq_) + "}");

    // 3. 阻塞等待 Plugin 回复 (UDS recv = 同步信号)
    Message reply;
    if (receiveMessageWithTimeout(socket_, reply, config_.timeout)) {
        if (reply.type == "done") {
            deserializeFromShm(shm_, ctx);
        } else {
            ctx.setError(filterName_, reply.payload.value_or("unknown error"));
        }
    } else {
        ctx.setError(filterName_, "timeout or connection broken");
    }
}

// Plugin 端 (PluginRuntime)
void PluginRuntime::run() {
    while (running_) {
        // recv() 阻塞直到 Host 发来消息 (同时也是同步等待信号)
        auto msg = receiveMessage(socket_);

        if (msg.type == "exec") {
            deserializeFromShm(shm_, ctx_);

            try {
                plugin_->process(ctx_);
                serializeToShm(ctx_, shm_);
                sendMessage(socket_, R"({"type":"done","seq":)" + msg.seq + "}");
            } catch (const std::exception& e) {
                sendMessage(socket_, R"({"type":"error","seq":)"
                    + msg.seq + R"(,"payload":"exception: )" + e.what() + R"("})");
            } catch (...) {
                sendMessage(socket_, R"({"type":"error","seq":)"
                    + msg.seq + R"(,"payload":"unknown exception"})");
            }
            // 注意: 不需要额外的同步信号, send("done") 本身就是
        } else if (msg.type == "shutdown") {
            running_ = false;
        }
    }
}
```

---

## 7. 异常与进程隔离

### 7.1 进程级隔离

每个 filter 在独立子进程中运行，**任一进程崩溃不影响其他进程**：

```
[Host Process]              [normalize 进程]     [analyze 进程]
     │                            │                    │
     │── exec → normalize         │                    │
     │── exec → analyze           │                    │
     │                            │── SIGSEGV          │
     │  UDS recv() 超时          X                    │── process() 正常
     │  Socket 断开               │                    │── send("done")
     │                            │                    │
     │  PluginProcessManager::    │                    │
     │    onProcessCrashed("normalize")                │
     │    ├── 记录错误日志                               │
     │    ├── 标记 normalize Node = ERROR               │
     │    ├── 重启 normalize 子进程                      │
     │    └── Taskflow 继续: analyze 正常完成             │
     │                            │                    │
     │  [Taskflow] decoder → (normalize:ERROR, analyze:OK) → encoder
```

**隔离效果对比：**

| 场景 | 单进程方案 | 多子进程方案 |
|------|-----------|-------------|
| normalize 崩溃 | 所有插件全挂 | 仅 normalize 失败，analyze 不受影响 |
| analyze 死循环 | 阻塞所有后续节点 | 仅 analyze 超时，normalize 正常 |
| 并行分支执行 | 伪并行（单进程排队） | 真实 OS 级并行 |

### 7.2 进程监控与自愈

```cpp
class PluginProcessManager {
public:
    void startAll(const std::vector<FilterDef>& filters);
    void shutdownAll();

    void onProcessExited(const std::string& name, int exitCode);
    void onProcessCrashed(const std::string& name);

private:
    std::map<std::string, FilterProcess> processes_;
    Poco::Process::Args buildArgs(const FilterDef& filter);
    void launch(const std::string& name);
    void restart(const std::string& name);
};
```

- 每个子进程退出时，`PluginProcessManager` 通过 `Poco::ProcessHandle` 获取退出码
- 非零退出码或意外断开 → 判定为崩溃 → 记录日志 + 可选重启
- 重启策略可配置：`{"max_restarts": 3, "restart_delay_ms": 1000}`

### 7.3 超时机制

```cpp
struct ShmProxyConfig {
    std::chrono::milliseconds timeout{5000};  // 默认 5s
    int max_retries{0};                       // 0 = 不重试
};
```

超时后，Host 将 Taskflow 节点标记为 `ERROR`，可选择跳过或终止整条管道。

### 7.4 插件内异常隔离

在每个子进程内部，`PluginRuntime` 对 `process()` 调用包裹 try-catch：

```cpp
void PluginRuntime::execute() {
    try {
        plugin_->process(ctx_);
        sendMessage(socket_, buildDoneMsg(seq_));
    } catch (const PluginException& e) {
        sendError("PluginException: " + std::string(e.what()));
    } catch (const std::exception& e) {
        sendError("std::exception: " + std::string(e.what()));
    } catch (...) {
        sendError("unknown non-C++ exception");
    }
    // send() 本身就是对 Host 的同步信号，无需额外同步原语
}
```

---

## 8. Taskflow 集成

### 8.1 节点封装

每个 Taskflow 节点 = 一个 `ShmProxy`，它与且仅与一个 filter 子进程通信：

```cpp
class ShmProxy {
public:
    ShmProxy(const std::string& filterName,
             PluginProcessManager& mgr,
             ShmProxyConfig config);

    void process(Context& ctx);

private:
    std::string filterName_;
    PluginProcessManager& mgr_;
    ShmProxyConfig config_;
};

// Taskflow 使用方式:
tf::Taskflow taskflow;
std::unordered_map<std::string, tf::Task> tasks;

// 1. 为每个 filter 创建 ShmProxy 并注册为 Task
for (auto& filterDef : config.filters) {
    auto& proxy = shmProxies_.emplace_back(
        filterDef.name, processMgr_, shmConfig
    );
    tasks[filterDef.name] = taskflow.emplace([&proxy, &ctx]() {
        proxy.process(ctx);
    });
}

// 2. 根据 edges 建立依赖关系
for (auto& edge : config.edges) {
    tasks[edge.from].precede(tasks[edge.to]);
}

// 3. 并行执行
tf::Executor executor(4);  // 4 个工作线程
executor.run(taskflow).wait();
```

### 8.2 物理并行示例

```json
{
  "filters": [
    {"name": "decoder",  "lib": "libdecode.so",   "config": {"type": "base64"}},
    {"name": "normalize","lib": "libnorm.so",      "config": {"scale": 1.0}},
    {"name": "analyze",  "lib": "libanalyze.so",   "config": {}},
    {"name": "encoder",  "lib": "libencode.so",    "config": {"format": "json"}}
  ],
  "edges": [
    {"from": "decoder",   "to": "normalize"},
    {"from": "decoder",   "to": "analyze"},
    {"from": "normalize", "to": "encoder"},
    {"from": "analyze",   "to": "encoder"}
  ]
}
```

```
物理执行:

时间线 ──►

decoder进程  ████████████
                        │
normalize进程           ████████████
                        │
analyze进程             ██████████████████
                                      │
encoder进程                            ████████████

←─── normalize 与 analyze 真实物理并行 ──→
```

### 8.3 ShmProxy 上下文传播

`Context` 在 Taskflow 节点间传递的方式：

```cpp
// Context 是一个引用计数的共享对象
using ContextPtr = std::shared_ptr<Context>;

tf::Taskflow taskflow;
auto ctx = std::make_shared<Context>();
ctx->set("input", rawData);

for (auto& filterDef : config.filters) {
    tasks[filterDef.name] = taskflow.emplace([&proxy, ctx]() {
        proxy.process(*ctx);
    });
}
executor.run(taskflow).wait();

// 执行完成后从 ctx 取最终结果
auto result = ctx->get<std::string>("encoder_output");
```

---

## 9. 项目结构

```
plugin/
├── CMakeLists.txt                 # 顶层 CMake
├── conanfile.txt                  # Conan 依赖声明
├── config/
│   └── pipeline.json              # 默认管道配置
├── include/
│   ├── plugin/
│   │   ├── FilterPlugin.h         # 插件基类
│   │   ├── PluginVersion.h        # 版本声明
│   │   ├── PluginFactory.h        # 工厂宏
│   │   └── PluginState.h          # 状态枚举
│   ├── host/
│   │   ├── ShmProxy.h             # SHM 节点代理 (Taskflow 节点)
│   │   ├── PluginProcessManager.h # 子进程池管理器
│   │   ├── ShmChannel.h           # 共享内存通道封装
│   │   └── MessageClient.h        # 消息客户端 (Host 端)
│   └── plugin_runtime/
│       ├── PluginRuntime.h        # 插件进程主循环
│       ├── PluginLoader.h         # 单插件加载器
│       └── MessageServer.h        # 消息服务端 (Plugin 端)
├── src/
│   ├── host/
│   │   ├── main.cpp               # Host 入口
│   │   ├── ShmProxy.cpp
│   │   ├── PluginProcessManager.cpp
│   │   ├── ShmChannel.cpp
│   │   └── MessageClient.cpp
│   └── plugin_runtime/
│       ├── main.cpp               # Plugin Process 入口 (所有 filter 共用)
│       ├── PluginRuntime.cpp
│       ├── PluginLoader.cpp
│       └── MessageServer.cpp
├── plugins/                       # 插件 .so 示例
│   ├── CMakeLists.txt
│   ├── decoder/
│   │   ├── CMakeLists.txt
│   │   └── DecoderPlugin.cpp
│   ├── normalize/
│   │   ├── CMakeLists.txt
│   │   └── NormalizePlugin.cpp
│   ├── analyze/
│   │   ├── CMakeLists.txt
│   │   └── AnalyzePlugin.cpp
│   └── encoder/
│       ├── CMakeLists.txt
│       └── EncoderPlugin.cpp
├── tests/
│   ├── CMakeLists.txt
│   ├── test_shm_channel.cpp
│   ├── test_plugin_loader.cpp
│   └── test_pipeline_integration.cpp
└── docs/
    └── PLUGIN-SYSTEM-DESIGN.md
```

**关键变化说明：**

- `PluginRegistry` → `PluginLoader`：不再维护多插件注册表，只加载一个 `.so`
- `plugin_runtime/main.cpp` 是所有 filter 子进程的**同一个入口**，通过 `--name` 和 `--lib` 参数区分
- 每个 filter 子进程只链接自己的 `.so` 和 runtime 库，轻量启动

---

## 10. 构建系统

### 10.1 Conan 依赖

```ini
# conanfile.txt
[requires]
poco/1.13.3
taskflow/3.7.0

[generators]
CMakeDeps
CMakeToolchain

[options]
poco:shared=False
```

### 10.2 CMake 结构

```cmake
# 顶层 CMakeLists.txt
cmake_minimum_required(VERSION 3.22)
project(PluginPipeline VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Conan generated targets
find_package(Poco REQUIRED COMPONENTS Foundation Net Util)
find_package(Taskflow REQUIRED)

add_subdirectory(src/host)
add_subdirectory(src/plugin_runtime)
add_subdirectory(plugins)
add_subdirectory(tests)
```

### 10.3 构建命令

```bash
# 配置
conan install . --build=missing -s compiler.libcxx=libstdc++11
cmake --preset conan-default

# 构建
cmake --build build

# 运行
./build/bin/host --config config/pipeline.json
# Host 会自动启动子进程:
#   ./build/bin/plugin_process --name decoder  --lib plugins/libdecoder.so
#   ./build/bin/plugin_process --name normalize --lib plugins/libnorm.so
#   ./build/bin/plugin_process --name analyze   --lib plugins/libanalyze.so
#   ./build/bin/plugin_process --name encoder   --lib plugins/libencode.so
```

---

## 11. Demo 插件示例

### DecoderPlugin
- **输入**: 原始二进制 blob
- **输出**: 解码后的结构化数据 (JSON)
- **用途**: 展示数据接入

### NormalizePlugin
- **输入**: 结构化数值数据
- **输出**: 归一化后的数据
- **用途**: 展示数据变换过滤

### AnalyzerPlugin
- **输入**: 结构化数据
- **输出**: 统计指标
- **用途**: 与 normalize 物理并行，展示多进程并行

### EncoderPlugin
- **输入**: normalize + analyze 的结果
- **输出**: 最终编码输出
- **用途**: 展示多输入节点、数据汇聚

---

## 12. Demo 核心展示点

| 设计维度 | Demo 中如何体现 |
|---------|----------------|
| **接口兼容性** | 一个 major=2 的旧插件被 `PluginLoader` 拒绝加载，上报 error 给 Host |
| **动态库加载** | 每个子进程启动后加载单个 `.so`，`PluginLoader` 封装 POCO ClassLoader |
| **生命周期** | 子进程启动→init→process(多次)→finalize→退出，Host 跟踪每个子进程状态 |
| **进程隔离(关键)** | 手动 kill normalize 进程，analyze 毫发无伤；Host 检测后重启 normalize |
| **物理并行(关键)** | normalize 与 analyze 在各自进程中真实并行，`ps` 可见两个进程同时运行 |
| **通讯机制** | Taskflow 图中每个节点通过专属 SHM + Socket 与对应子进程交互 |
| **异常隔离** | 插件 `process()` 内抛异常，子进程捕获后报 error，不影响 Host 和其他子进程 |
| **DAG 编排** | decoder → (normalize \|\| analyze) → encoder，Taskflow 自动调度并行节点 |

### 演示场景

```
场景 1: 正常运行
  $ ./build/bin/host --config config/pipeline.json
  > [INFO] 启动 decoder (PID 1234)
  > [INFO] 启动 normalize (PID 1235)
  > [INFO] 启动 analyze (PID 1236)
  > [INFO] 启动 encoder (PID 1237)
  > [INFO] decoder → normalize + analyze → encoder 完成

场景 2: 进程崩溃隔离
  $ kill -9 1235  (模拟 normalize 进程崩溃)
  > [ERROR] normalize 进程意外退出，exit code: -9
  > [INFO] analyze 正常完成
  > [INFO] normalize 节点标记为 ERROR，管道继续执行

场景 3: 物理并行验证
  $ ps aux | grep plugin_process
  > ... plugin_process --name normalize
  > ... plugin_process --name analyze
  > ... (两个进程同时存在，真实并行)
```

---

## 13. 后续可扩展方向

- **热插拔**：运行时替换单个 filter 的子进程，无需重启整条管道
- **动态图重配置**：根据运行时指标调整 pipeline 拓扑
- **资源限制**：cgroup 限制每个子进程的 CPU/内存
- **监控指标**：Prometheus 导出每个 filter 的处理延迟和吞吐量
