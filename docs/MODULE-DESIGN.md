# Module Design Document — 插件系统模块详细设计

> 日期：2026-06-07
> 基于总体设计方案 `PLUGIN-SYSTEM-DESIGN.md` 的模块级细化
> 对应目录结构 `include/` 和 `src/` 下的每个模块

---

## 目录

1. [模块划分总览](#1-模块划分总览)
2. [Common 模块](#2-common-模块)
3. [Host 模块](#3-host-模块)
4. [Plugin Runtime 模块](#4-plugin-runtime-模块)
5. [Plugin 接口模块 (.so)](#5-plugin-接口模块-so)
6. [Taskflow 集成层](#6-taskflow-集成层)
7. [模块依赖关系图](#7-模块依赖关系图)
8. [关键流程时序](#8-关键流程时序)
9. [错误码与日志约定](#9-错误码与日志约定)

---

## 1. 模块划分总览

```
┌──────────────────────────────────────────────────────────────────┐
│  Module Dependency                                               │
│                                                                  │
│  ┌──────────┐    ┌───────────────────┐                          │
│  │ host::   │───▶│  common::          │◀───────────┐            │
│  │ Pipeline │    │  ShmChannel        │            │            │
│  │ Context  │    │  Message           │            │            │
│  │          │    │  Protocol          │            │            │
│  └──────────┘    └───────────────────┘            │            │
│       │                                            │            │
│       │ (依赖)                                      │ (依赖)     │
│       ▼                                            ▼            │
│  ┌────────────────────────────────────────────────────────┐     │
│  │  taskflow::                                             │     │
│  │  Integration Layer (强依赖 common::)                     │     │
│  └────────────────────────────────────────────────────────┘     │
│       │                                            │            │
│       ▼                                            ▼            │
│  ┌──────────┐    ┌───────────────────┐                          │
│  │ plugin_  │───▶│  common::          │◀───────────┐            │
│  │ runtime::│    │  ShmChannel        │            │            │
│  │ Plugin   │    │  Message           │            │            │
│  │ Runtime  │    │  Protocol          │            │            │
│  └──────────┘    └───────────────────┘            │            │
│       │                                            │            │
│       ▼                                            ▼            │
│  ┌────────────────────────────────────────────────────────┐     │
│  │  plugin::                                               │     │
│  │  FilterPlugin Interface (.so ABI)                       │     │
│  └────────────────────────────────────────────────────────┘     │
└──────────────────────────────────────────────────────────────────┘
```

| 模块 | 目录 | 链接目标 | 说明 |
|------|------|---------|------|
| `common` | `include/common/` | host + plugin_runtime | 共享类型、SHM 封装、消息协议 |
| `host` | `src/host/` | host 可执行文件 | 编排、进程管理、Taskflow 集成 |
| `plugin_runtime` | `src/plugin_runtime/` | plugin_process 可执行文件 | 子进程入口、消息循环、插件加载 |
| `plugin` | `include/plugin/` | 插件 `.so` | 插件基类、版本、工厂宏 |

---

## 2. Common 模块

### 2.1 Context — 数据上下文

**文件：** `include/common/Context.h`, `src/common/Context.cpp`

**职责：** 在 Taskflow 节点（ShmProxy）间传递的数据载体。可序列化/反序列化到 SharedMemory。

```cpp
// include/common/Context.h
#pragma once
#include <string>
#include <vector>
#include <memory>
#include <any>
#include <map>
#include <stdexcept>

class Context {
public:
    Context() = default;

    // 写操作
    void set(const std::string& key, const std::vector<char>& data);
    void set(const std::string& key, const std::string& data);

    // 读操作
    bool has(const std::string& key) const;
    std::vector<char> getBlob(const std::string& key) const;
    std::string getString(const std::string& key) const;

    // 枚举
    std::vector<std::string> keys() const;

    // 错误记录 (节点处理失败时写入)
    void setError(const std::string& node, const std::string& message);
    bool hasError(const std::string& node) const;
    std::string getError(const std::string& node) const;

    // 序列化 <-> std::vector<char> (用于 SHM 传输)
    std::vector<char> serialize() const;
    static Context deserialize(const std::vector<char>& data);

private:
    // 用 vector<char> 统一存储，避免 std::any 的序列化难题
    std::map<std::string, std::vector<char>> data_;
    std::map<std::string, std::string> errors_;

    // 遍历追踪 (记录经过的 filter 链)
    std::vector<std::string> trace_;
};
```

**序列化格式（内部）：**

```
[4 bytes] key_count
    [4 bytes] key_len   [key_len bytes] key
    [4 bytes] val_len   [val_len bytes] value
    ... (repeat for each key)
[4 bytes] error_count
    [4 bytes] node_len  [node_len bytes] node
    [4 bytes] msg_len   [msg_len bytes] message
    ... (repeat for each error)
```

**线程安全性：** 非线程安全。每个 Taskflow 节点串行访问。如需并发读写同一 Context，由调用方加锁。

---

### 2.2 ShmChannel — 共享内存通道

**文件：** `include/common/ShmChannel.h`, `src/common/ShmChannel.cpp`

**职责：** 封装 `Poco::SharedMemory`，提供固定布局的读/写操作。Host 和 Plugin 进程各持一端。

```cpp
// include/common/ShmChannel.h
#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <memory>

#include <Poco/SharedMemory.h>

// SharedMemory 头部
struct ShmHeader {
    uint32_t magic;           // 0x504C5547 ("PLUG")
    uint32_t version;         // 布局版本 (当前 = 1)
    uint64_t data_in_offset;  // 输入区起始偏移
    uint64_t data_in_size;    // 输入数据有效字节数
    uint64_t data_out_offset; // 输出区起始偏移
    uint64_t data_out_size;   // 输出数据有效字节数
    char     reserved[224];   // 填充到 256 字节
};
static_assert(sizeof(ShmHeader) == 256);

// 共享内存总大小 = header + data_in + data_out
struct ShmLayout {
    static constexpr size_t HEADER_SIZE  = 256;
    static constexpr size_t DATA_SIZE    = 8 * 1024 * 1024; // 8MB
    static constexpr size_t TOTAL_SIZE   = HEADER_SIZE + 2 * DATA_SIZE;

    static size_t dataInOffset()  { return HEADER_SIZE; }
    static size_t dataInSize()    { return DATA_SIZE; }
    static size_t dataOutOffset() { return HEADER_SIZE + DATA_SIZE; }
    static size_t dataOutSize()   { return DATA_SIZE; }
};

class ShmChannel {
public:
    // 创建端 (Host): 创建或打开已存在的 SHM 区域
    // name = "decoder" → /plugin_decoder_shm
    explicit ShmChannel(const std::string& filterName, bool create);

    ~ShmChannel();

    // 写入输入区
    void writeInput(const std::vector<char>& data);

    // 从输出区读取
    std::vector<char> readOutput() const;

    // 查询状态
    bool isValid() const;
    std::string name() const;

private:
    std::string shmName_;           // /plugin_{name}_shm
    std::unique_ptr<Poco::SharedMemory> shm_;
    ShmHeader* header_ = nullptr;
    char* dataIn_ = nullptr;
    char* dataOut_ = nullptr;
};
```

**关键算法：**

```
writeInput(data):
  1. if data.size() > ShmLayout::DATA_SIZE → 截断/报错
  2. memcpy(dataIn_, data.data(), data.size())
  3. header_->data_in_size = data.size()

readOutput():
  1. 检查 header_->data_out_size
  2. 返回 vector<char>(dataOut_, dataOut_ + data_out_size)
```

**线程安全性：** 非线程安全。Host 端的 ShmProxy 在 Taskflow 中串行调用。

---

### 2.3 Message — 消息协议

**文件：** `include/common/Message.h`, `src/common/Message.cpp`

**职责：** 定义 UDS 消息格式和序列化。

```cpp
// include/common/Message.h
#pragma once
#include <string>
#include <vector>
#include <optional>
#include <Poco/Net/StreamSocket.h>

// 消息类型
enum class MessageType : uint8_t {
    INIT     = 0,  // Host → Plugin: 初始化配置
    EXEC     = 1,  // Host → Plugin: 执行 filter
    DONE     = 2,  // Plugin → Host: 执行成功
    ERROR    = 3,  // Plugin → Host: 执行异常
    SHUTDOWN = 4,  // Host → Plugin: 优雅终止
};

struct Message {
    MessageType type;
    uint32_t    seq;         // 序列号
    std::string payload;     // JSON 字符串 (可选)
};

// 序列化格式: [type:1][seq:4][payload_len:4][payload:payload_len]
// 定长头部 + 变长负载

class MessageCodec {
public:
    static std::vector<char> encode(const Message& msg);
    static Message decode(const std::vector<char>& data);
};

// 读写封装 (带长度前缀)
class MessageStream {
public:
    explicit MessageStream(Poco::Net::StreamSocket& socket);

    void send(const Message& msg);
    bool tryReceive(Message& msg, int timeoutMs);  // 超时返回 false
    Message receive();                              // 阻塞

private:
    Poco::Net::StreamSocket& socket_;
};
```

**消息二进制格式：**

```
 0                   1                   2                   3
 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
┌─────────────────────────────────────────────────────────────────┐
│  type (1B)    │          seq (4B, big-endian)                   │
├─────────────────────────────────────────────────────────────────┤
│                   payload_len (4B, big-endian)                  │
├─────────────────────────────────────────────────────────────────┤
│                                                                 │
│                    payload (payload_len bytes)                   │
│                                                                 │
└─────────────────────────────────────────────────────────────────┘
```

---

## 3. Host 模块

### 3.1 PluginProcessManager — 子进程池管理器

**文件：** `include/host/PluginProcessManager.h`, `src/host/PluginProcessManager.cpp`

**职责：** 管理所有 filter 子进程的创建、监控、重启、终止。全局唯一实例。

```cpp
// include/host/PluginProcessManager.h
#pragma once
#include <string>
#include <map>
#include <memory>
#include <functional>
#include <Poco/Process.h>
#include <Poco/Net/LocalSocket.h>

#include "common/ShmChannel.h"
#include "common/Message.h"
#include "plugin/PluginState.h"

struct FilterDef {
    std::string name;
    std::string libPath;
    std::string config;       // JSON 初始化配置
};

struct FilterProcess {
    std::string name;
    std::string libPath;
    Poco::ProcessHandle handle;
    PluginState state;
    std::string lastError;

    std::unique_ptr<ShmChannel> shm;
    std::unique_ptr<Poco::Net::LocalSocket> socket;
};

struct ProcessManagerConfig {
    int max_restarts = 3;
    int restart_delay_ms = 1000;
    int connect_timeout_ms = 5000;
};

class PluginProcessManager {
public:
    using ProcessEventCallback = std::function<void(
        const std::string& name, PluginState state, const std::string& error)>;

    explicit PluginProcessManager(ProcessManagerConfig config = {});

    ~PluginProcessManager();

    // 启动所有 filter 子进程
    // 对每个 FilterDef: launch → wait connect → send init → wait done
    void startAll(const std::vector<FilterDef>& filters);

    // 启动单个 filter
    void start(const FilterDef& filter);

    // 优雅终止所有子进程
    void shutdownAll();

    // 获取某个 filter 的通讯通道 (ShmProxy 使用)
    Poco::Net::LocalSocket& getSocket(const std::string& name);
    ShmChannel& getShmChannel(const std::string& name);

    // 查询进程状态
    PluginState getState(const std::string& name) const;
    bool isRunning(const std::string& name) const;

    // 事件回调 (通知 PipelineContext 状态变更)
    void setEventCallback(ProcessEventCallback cb);

private:
    ProcessManagerConfig config_;
    std::map<std::string, FilterProcess> processes_;
    ProcessEventCallback eventCb_;

    std::string buildShmName(const std::string& name) const;
    std::string buildSocketPath(const std::string& name) const;
    Poco::Process::Args buildArgs(const FilterDef& filter) const;

    void launch(const FilterDef& filter);
    void waitForConnect(const std::string& name);
    void sendInitConfig(const std::string& name);
    void monitor(const std::string& name);  // 异步监控线程
    void restart(const std::string& name);
    void setState(const std::string& name, PluginState state,
                  const std::string& error = "");
};
```

**关键流程：`startAll()`**

```
for each filter in filters:
  launch(filter):
    1. Poco::Process::launch(plugin_process, args)
    2. 记录 PID, 状态 = CREATED
    3. 创建 ShmChannel (create=true, 作为 SHM 创建方)
    4. 创建 LocalSocket 并 connect 到 /tmp/plugin_{name}.sock
       (重试直到连接成功或超时)
    5. 状态 = LOADED
    6. 发送 init 消息
       Host → Plugin: {"type":"init","seq":1,"payload":config}
       Plugin → Host: {"type":"done","seq":1}
    7. 状态 = INITIALIZED

  monitor(name):               (异步线程)
    1. Poco::ProcessHandle::wait() 阻塞直到子进程退出
    2. 获取退出码
    3. if 退出码 != 0:
        状态 = ERROR
        触发 event callback
        if restart_count < max_restarts:
          等待 restart_delay_ms 后重启
```

**异常处理：**

| 场景 | 行为 |
|------|------|
| 子进程启动失败 | 状态 = ERROR, 回调通知 PipelineContext |
| 子进程启动后连接超时 | kill 子进程, 清理 SHM/Socket, 状态 = ERROR |
| 运行时子进程崩溃 | 异步监控线程检测到, 状态 = ERROR, 可选重启 |
| 子进程重启超限 | 不再重启, 保持 ERROR, 等待人工干预 |

---

### 3.2 ShmProxy — Taskflow 节点代理

**文件：** `include/host/ShmProxy.h`, `src/host/ShmProxy.cpp`

**职责：** 每个 Taskflow 图的节点对应一个 ShmProxy。封装一次 SHM 读写 + 消息交互。被 Taskflow 的 task 调用。

```cpp
// include/host/ShmProxy.h
#pragma once
#include <string>
#include <chrono>

#include "common/Context.h"
#include "common/Message.h"
#include "host/PluginProcessManager.h"

struct ShmProxyConfig {
    std::chrono::milliseconds timeout{5000};
    int max_retries{0};
};

class ShmProxy {
public:
    ShmProxy(const std::string& filterName,
             PluginProcessManager& mgr,
             ShmProxyConfig config = {});

    // 核心方法 (被 Taskflow task 调用)
    void process(Context& ctx);

    const std::string& filterName() const { return filterName_; }

private:
    std::string filterName_;
    PluginProcessManager& mgr_;
    ShmProxyConfig config_;

    uint32_t seq_ = 0;

    // 序列化/反序列化 Context ↔ SHM
    std::vector<char> serializeContext(const Context& ctx) const;
    Context deserializeContext(const std::vector<char>& data) const;
};
```

**关键算法：`process(ctx)`**

```
void ShmProxy::process(Context& ctx) {
    // 1. 检查对应子进程是否存活
    if (!mgr_.isRunning(filterName_)) {
        ctx.setError(filterName_, "process not running");
        return;
    }

    // 2. 序列化 Context 到 SHM
    auto& shm = mgr_.getShmChannel(filterName_);
    auto serialized = serializeContext(ctx);
    shm.writeInput(serialized);

    // 3. 发送 exec 指令
    auto& socket = mgr_.getSocket(filterName_);
    MessageStream ms(socket);
    ms.send({MessageType::EXEC, ++seq_, ""});

    // 4. 等待响应 (带超时)
    Message reply;
    if (ms.tryReceive(reply, config_.timeout.count())) {
        if (reply.type == MessageType::DONE) {
            auto output = shm.readOutput();
            auto resultCtx = deserializeContext(output);
            // 将结果合并到当前的 ctx
            mergeContext(ctx, resultCtx);
        } else {
            // ERROR 响应
            ctx.setError(filterName_,
                reply.payload.empty() ? "plugin error" : reply.payload);
        }
    } else {
        // 超时
        ctx.setError(filterName_, "timeout");
        // 如果启用了重试并且 seq 很小: retry
    }
}
```

**合并策略 `mergeContext()`：**

- 输出 Context 中的 key 覆盖到当前 ctx
- 错误信息追加到当前 ctx 的 errors_
- trace_ 记录 filterName_

---

### 3.3 PipelineContext — 管道编排上下文

**文件：** `include/host/PipelineContext.h`, `src/host/PipelineContext.cpp`

**职责：** 承上启下：读取配置 → 初始化 ProcessManager → 构建 Taskflow 图 → 执行 → 返回结果。

```cpp
// include/host/PipelineContext.h
#pragma once
#include <string>
#include <vector>
#include <memory>
#include <taskflow/taskflow.hpp>

#include "common/Context.h"
#include "host/PluginProcessManager.h"
#include "host/ShmProxy.h"

struct PipelineConfig {
    std::vector<FilterDef> filters;
    struct Edge {
        std::string from;
        std::string to;
    };
    std::vector<Edge> edges;
    int numThreads = 4;
    ShmProxyConfig shmConfig;
    ProcessManagerConfig procConfig;
};

class PipelineContext {
public:
    PipelineContext();
    ~PipelineContext();

    // 从 JSON 文件加载配置
    bool loadConfig(const std::string& path);

    // 初始化所有子进程
    bool initialize();

    // 执行一次管道
    // input: 外部数据写入 Context 的初始 key
    Context run(Context input);

    // 清理
    void shutdown();

private:
    PipelineConfig config_;
    PluginProcessManager procMgr_;
    std::vector<std::unique_ptr<ShmProxy>> proxies_;
    tf::Taskflow taskflow_;
    tf::Executor executor_;

    void buildGraph();
};
```

**关键流程：`run()`**

```
Context PipelineContext::run(Context input) {
    // 1. 构建 Taskflow 图 (首次或配置变化时)
    buildGraph();

    // 2. 共享 Context (引用计数)
    auto ctx = std::make_shared<Context>(std::move(input));

    // 3. 执行
    executor_.run(taskflow_, [ctx](){}).wait();

    // 4. 返回结果
    return *ctx;
}

void PipelineContext::buildGraph() {
    taskflow_.clear();
    proxies_.clear();

    std::unordered_map<std::string, tf::Task> tasks;

    for (auto& filterDef : config_.filters) {
        auto& proxy = proxies_.emplace_back(
            std::make_unique<ShmProxy>(
                filterDef.name, procMgr_, config_.shmConfig
            )
        );
        tasks[filterDef.name] = taskflow_.emplace([p = proxy.get()]() {
            // 每个 task 需要自己的 Context 引用，
            // 但 Context 是外部传入的，所以这里不捕获
        });
    }

    for (auto& edge : config_.edges) {
        tasks[edge.from].precede(tasks[edge.to]);
    }
}
```

**注意：** ShmProxy 的 `process(Context&)` 需要传入 Context。实际实现中，Taskflow task 通过 lambda 捕获 shared_ptr<Context> 来传递。

---

### 3.4 Host main.cpp

**文件：** `src/host/main.cpp`

**职责：** 入口，解析命令行参数，初始化 PipelineContext，执行。

```cpp
// src/host/main.cpp (伪代码)
int main(int argc, char* argv[]) {
    // 1. 解析参数
    //    --config path/to/pipeline.json
    //    --input  path/to/input.dat (可选)
    std::string configPath = parseArg(argc, argv, "--config", "config/pipeline.json");
    std::string inputPath  = parseArg(argc, argv, "--input", "");

    // 2. 加载配置
    PipelineContext pipeline;
    if (!pipeline.loadConfig(configPath)) {
        std::cerr << "Failed to load config\n";
        return 1;
    }

    // 3. 初始化子进程
    if (!pipeline.initialize()) {
        std::cerr << "Failed to initialize sub-processes\n";
        return 1;
    }

    // 4. 准备输入
    Context input;
    if (!inputPath.empty()) {
        auto data = readFile(inputPath);
        input.set("input", data);
    }

    // 5. 执行
    auto result = pipeline.run(std::move(input));

    // 6. 输出结果
    auto output = result.getString("encoder_output");
    std::cout << "Result: " << output << "\n";

    // 7. 清理
    pipeline.shutdown();
    return 0;
}
```

---

## 4. Plugin Runtime 模块

### 4.1 PluginRuntime — 插件进程主循环

**文件：** `include/plugin_runtime/PluginRuntime.h`, `src/plugin_runtime/PluginRuntime.cpp`

**职责：** 每个 filter 子进程的入口主循环。加载 `.so` → 等待消息 → 读写 SHM → 调用 filter → 回复。

```cpp
// include/plugin_runtime/PluginRuntime.h
#pragma once
#include <string>
#include <memory>
#include <atomic>
#include <Poco/Net/LocalSocket.h>
#include <Poco/Net/LocalServerSocket.h>

#include "common/ShmChannel.h"
#include "common/Message.h"
#include "plugin_runtime/PluginLoader.h"

struct RuntimeConfig {
    std::string filterName;     // --name
    std::string libPath;        // --lib
    std::string initConfig;     // --config (JSON)
};

class PluginRuntime {
public:
    explicit PluginRuntime(const RuntimeConfig& config);
    ~PluginRuntime();

    // 启动 (阻塞直到 shutdown)
    void run();

    // 请求停止
    void stop();

private:
    RuntimeConfig config_;
    std::unique_ptr<ShmChannel> shm_;
    std::unique_ptr<PluginLoader> loader_;
    FilterPlugin* plugin_ = nullptr;

    Poco::Net::LocalServerSocket serverSocket_;
    std::unique_ptr<Poco::Net::LocalSocket> clientSocket_;
    std::atomic<bool> running_{true};

    uint32_t seq_ = 0;

    // 设置 SHM + Socket 监听
    bool setupIpc();

    // 处理一次消息
    void handleMessage(const Message& msg);

    // plugin 调用封装 (含异常隔离)
    void executePlugin();

    // Context 序列化/反序列化
    Context deserializeInput();
    void serializeOutput(const Context& ctx);
};
```

---

### 4.2 关键流程：`run()`

```
void PluginRuntime::run() {
    // 1. 创建 SHM 通道 (create=false, 作为 SHM 连接方)
    shm_ = std::make_unique<ShmChannel>(config_.filterName, false);

    // 2. 创建 LocalServerSocket, 监听 /tmp/plugin_{name}.sock
    serverSocket_ = Poco::Net::LocalServerSocket(buildSocketPath(config_.filterName));

    // 3. 等待 Host 连接
    clientSocket_ = std::make_unique<Poco::Net::LocalSocket>(
        serverSocket_.acceptConnection()
    );
    MessageStream ms(*clientSocket_);

    // 4. 加载插件 .so
    loader_ = std::make_unique<PluginLoader>();
    plugin_ = loader_->load(config_.libPath);
    // 如果加载失败, 发送 error 并退出

    // 5. 等待 Host 的 init 指令
    auto initMsg = ms.receive();
    if (initMsg.type == MessageType::INIT) {
        plugin_->initialize(initMsg.payload);
        ms.send({MessageType::DONE, initMsg.seq, ""});
    }

    // 6. 主消息循环
    while (running_) {
        Message msg;
        if (!ms.tryReceive(msg, 1000)) {
            // 超时, 检查 running_ 标志
            continue;
        }

        switch (msg.type) {
        case MessageType::EXEC:
            executePlugin();
            ms.send({MessageType::DONE, msg.seq, ""});
            break;

        case MessageType::SHUTDOWN:
            running_ = false;
            break;

        default:
            // 未知消息, 忽略
            break;
        }
    }

    // 7. 清理
    plugin_->finalize();
    loader_->unload();
}
```

### 4.3 PluginLoader — 单插件加载器

**文件：** `include/plugin_runtime/PluginLoader.h`, `src/plugin_runtime/PluginLoader.cpp`

**职责：** 封装 POCO `ClassLoader`，加载单个 `.so`，校验版本。

```cpp
// include/plugin_runtime/PluginLoader.h
#pragma once
#include <string>
#include <Poco/ClassLoader.h>

#include "plugin/FilterPlugin.h"
#include "plugin/PluginVersion.h"

struct LoadResult {
    bool success = false;
    std::string error;
    FilterPlugin* instance = nullptr;
    PluginVersion version{0, 0};
    std::string name;
};

class PluginLoader {
public:
    PluginLoader();
    ~PluginLoader();

    // 加载 .so 并创建插件实例
    // 包含: 加载 → 读版本 → 校验 → 创建
    // 失败时返回 LoadResult{success=false, error="..."}
    LoadResult load(const std::string& libPath);

    // 卸载
    void unload();

    // 查询已加载的插件信息
    const LoadResult& result() const { return result_; }

private:
    Poco::ClassLoader<FilterPlugin> loader_;
    LoadResult result_;

    // 读取 extern "C" 符号
    PluginVersion readVersion(const std::string& libPath);
    std::string readName(const std::string& libPath);
};
```

**关键算法：`load()`**

```
LoadResult PluginLoader::load(const std::string& libPath) {
    // 1. POCO ClassLoader 加载 .so
    try {
        loader_.loadLibrary(libPath);
    } catch (const Poco::Exception& e) {
        return {false, "loadLibrary failed: " + std::string(e.what())};
    }

    // 2. 读取 PLUGIN_API_VERSION 符号
    PluginVersion ver = readVersion(libPath);
    if (ver.major == 0 && ver.minor == 0) {
        loader_.unloadLibrary(libPath);
        return {false, "PLUGIN_API_VERSION symbol not found"};
    }

    // 3. 读取 PLUGIN_NAME 符号
    std::string name = readName(libPath);
    if (name.empty()) {
        loader_.unloadLibrary(libPath);
        return {false, "PLUGIN_NAME symbol not found"};
    }

    // 4. 版本校验 (与运行时约定的版本比对)
    constexpr PluginVersion HOST_VERSION = {1, 0};
    if (!compatible(HOST_VERSION, ver)) {
        loader_.unloadLibrary(libPath);
        return {false, "version mismatch: host="
            + std::to_string(HOST_VERSION.major) + "."
            + std::to_string(HOST_VERSION.minor)
            + " plugin=" + std::to_string(ver.major) + "."
            + std::to_string(ver.minor)};
    }

    // 5. 创建实例
    FilterPlugin* instance;
    try {
        instance = loader_.create(libPath, name);
    } catch (const Poco::Exception& e) {
        loader_.unloadLibrary(libPath);
        return {false, "create failed: " + std::string(e.what())};
    }

    result_ = {true, "", instance, ver, name};
    return result_;
}
```

---

### 4.4 Plugin Runtime main.cpp

**文件：** `src/plugin_runtime/main.cpp`

**职责：** 子进程入口。解析 CLI 参数，启动 PluginRuntime。

```cpp
// src/plugin_runtime/main.cpp (伪代码)
int main(int argc, char* argv[]) {
    // 1. 解析参数
    RuntimeConfig config;
    config.filterName = parseArg(argc, argv, "--name", "");
    config.libPath    = parseArg(argc, argv, "--lib", "");
    config.initConfig = parseArg(argc, argv, "--config", "{}");

    if (config.filterName.empty() || config.libPath.empty()) {
        std::cerr << "Usage: plugin_process --name <name> --lib <path> [--config <json>]\n";
        return 1;
    }

    // 2. 启动 runtime
    PluginRuntime runtime(config);
    runtime.run();

    return 0;
}
```

---

## 5. Plugin 接口模块 (.so)

### 5.1 FilterPlugin — 插件基类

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

**ABI 稳定性保证：**

- 基类 `FilterPlugin` 的虚函数表布局一旦发布（major 版本），禁止修改
- 新增虚函数只能在 minor 版本末尾追加，且必须有默认实现
- 禁止删除或重排虚函数
- `major` 版本变更意味着 ABI 完全重构

### 5.2 PluginVersion — 版本类型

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

### 5.3 PluginState — 状态枚举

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

### 5.4 PluginFactory — 工厂宏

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

### 5.5 插件 .so 示例

**文件：** `plugins/decoder/DecoderPlugin.cpp`

```cpp
#include "plugin/FilterPlugin.h"
#include "plugin/PluginVersion.h"
#include "plugin/PluginFactory.h"
#include "common/Context.h"

extern "C" {
    const PluginVersion PLUGIN_API_VERSION = {1, 0};
    const char* PLUGIN_NAME = "decoder";
}

class DecoderPlugin : public FilterPlugin {
public:
    static constexpr const char* kClassName = "decoder";

    void initialize(const std::string& config) override {
        // 解析 config...
    }

    void process(Context& ctx) override {
        auto input = ctx.getBlob("input");
        // ... 解码逻辑 ...
        ctx.set("decoded_data", decodedOutput);
    }

    void finalize() override {
        // 清理
    }

    std::string className() const override { return kClassName; }
};

IMPLEMENT_FILTER_PLUGIN(DecoderPlugin);
```

---

## 6. Taskflow 集成层

### 6.1 GraphBuilder — 图构建器

**文件：** `include/host/GraphBuilder.h`, `src/host/GraphBuilder.cpp`

**职责：** 将 `PipelineConfig` 描述的 filter + edges 转换为可执行的 Taskflow 图。

```cpp
// include/host/GraphBuilder.h
#pragma once
#include <string>
#include <vector>
#include <memory>
#include <taskflow/taskflow.hpp>

#include "common/Context.h"
#include "host/ShmProxy.h"

class GraphBuilder {
public:
    GraphBuilder();

    // 构建图
    // filters: 所有 filter 定义
    // edges:   依赖关系
    // shmProxies: 输出参数, 与 task 一一对应
    // 返回: input_task, output_task (可选, 用于数据注入/提取)
    std::pair<tf::Task, tf::Task> build(
        tf::Taskflow& taskflow,
        const std::vector<FilterDef>& filters,
        const std::vector<PipelineConfig::Edge>& edges,
        std::shared_ptr<Context> ctx,
        std::vector<std::unique_ptr<ShmProxy>>& shmProxies);
};
```

**使用示例：**

```cpp
void PipelineContext::buildGraph() {
    taskflow_.clear();
    proxies_.clear();

    auto sharedCtx = std::make_shared<Context>();

    auto [inputTask, outputTask] = builder_.build(
        taskflow_,
        config_.filters,
        config_.edges,
        sharedCtx,
        proxies_
    );

    // 可以在这里添加:
    // inputTask → 数据注入节点
    // outputTask ← 结果提取节点
}
```

### 6.2 Context 传递策略

由于 Taskflow 多个 task 共享同一个 `Context`，使用 `std::shared_ptr<Context>` 通过 lambda 捕获传递：

```cpp
// 每个 ShmProxy task 的 lambda:
tf::Task task = taskflow.emplace([proxy = proxy_.get(), ctx = sharedCtx_]() {
    proxy->process(*ctx);
});
```

**线程安全性说明：**

- Taskflow 的并行 task 可能同时访问 `Context`（写不同的 key 是安全的）
- 同一 key 的写发生在有依赖关系的节点间，天然串行
- 因此 `Context` 不需要额外加锁

### 6.3 动态图重建

当配置变更（或热插拔）时：

```cpp
void PipelineContext::rebuildGraph() {
    // 1. 等待当前执行完成
    executor_.wait_for_all();

    // 2. 重建
    buildGraph();

    // 3. 下次 run() 使用新图
}
```

---

## 7. 模块依赖关系图

```
                    ┌──────────────────────┐
                    │  3rd Party:          │
                    │  poco (Foundation,   │
                    │        Net, Util)    │
                    │  taskflow            │
                    └──────────┬───────────┘
                               │
                    ┌──────────▼───────────┐
                    │  common::            │
                    │  Context             │
                    │  ShmChannel          │
                    │  Message             │
                    └──┬───────────────┬───┘
                       │               │
              ┌────────▼───┐    ┌──────▼────────┐
              │ host::      │    │ plugin_       │
              │             │    │ runtime::     │
              │ PipelineCtx │    │ PluginRuntime │
              │ PluginProc  │    │ PluginLoader  │
              │ Manager     │    └──────┬────────┘
              │ ShmProxy    │           │
              │ GraphBuilder│           │
              └─────────────┘           │
                                        │ (加载 .so)
                                        ▼
                               ┌────────────────┐
                               │ plugin::        │
                               │ FilterPlugin    │
                               │ PluginVersion   │
                               │ PluginFactory   │
                               └────────────────┘
```

### 编译单元链接关系

```
host 可执行文件:
  - 自身: src/host/*.cpp
  - 依赖: src/common/*.cpp
  - 链接: Poco::Foundation, Poco::Net, Poco::Util, Taskflow

plugin_process 可执行文件:
  - 自身: src/plugin_runtime/*.cpp
  - 依赖: src/common/*.cpp
  - 链接: Poco::Foundation, Poco::Net

插件 .so:
  - 自身: plugins/*/Plugin.cpp
  - 依赖: 无 (编译时仅引用接口头文件, 运行时由 ClassLoader 加载)
  - 链接: Poco::Foundation
```

---

## 8. 关键流程时序

### 8.1 系统启动完整时序

```
Host                           PluginProcess(decoder)     PluginProcess(normalize)
────                           ──────────────────────     ───────────────────────
  │                                    │
  │ [PipelineContext::initialize()]    │
  │                                    │
  │ PluginProcessManager::startAll()   │
  │                                    │
  │ launch(decoder)                    │
  │── Poco::Process::launch()──────────►
  │   create ShmChannel(/plugin_decoder_shm)
  │   connect /tmp/plugin_decoder.sock │
  │                                    │  setupIpc():
  │                                    │    open ShmChannel
  │                                    │    listen /tmp/plugin_decoder.sock
  │         accept ◄───────────────────│
  │                                    │
  │   send init                             │
  │── {"type":"init","payload":...}─────►    │
  │                                    │  PluginLoader::load(libdecoder.so)
  │                                    │  decoder->initialize(config)
  │         ◄──── {"type":"done"}──────│
  │   state = INITIALIZED              │
  │                                    │
  │ launch(normalize)                  │
  │── Poco::Process::launch()───────────────────────────────►
  │   ... (同 decoder)                 │                    ...
  │                                    │
  │ [PipelineContext::run(input)]      │
  │ buildGraph()                       │
  │                                    │
  │ Taskflow Execute:                  │
  │  decoder Node                      │
  │    shmWrite(input)                 │
  │    send("exec") ──────────────────►│
  │                                    │  shmRead() → process() → shmWrite()
  │    recv ◄──────── "done" ─────────│
  │    shmRead()                       │
  │                                    │
  │  normalize Node (decoder 完成后)    │
  │    shmWrite(decoder output)        │
  │    send("exec") ─────────────────────────────────────────►
  │                                                           │ ...
  │  analyze Node (与 normalize 并行)   │
  │    ...                                                   │
  │                                    │
  │ [PipelineContext::shutdown()]      │
  │ send shutdown ────────────────────►│
  │ send shutdown ───────────────────────────────────────────►
  │ wait process exit                  │  exit(0)            exit(0)
  │                                    │
```

### 8.2 进程崩溃恢复时序

```
Host                           PluginProcess(normalize)
────                           ──────────────────────
  │                                    │
  │── exec → normalize                 │
  │                                    │── SIGSEGV
  │  recv() 超时 (timeout=5000ms)      X
  │  Socket 断开                       │
  │                                    │
  │ PluginProcessManager::             │
  │   monitor 线程检测到进程退出        │
  │   exit code = -9 (SIGSEGV)         │
  │                                    │
  │   1. state = ERROR                  │
  │   2. eventCb("normalize", ERROR)    │
  │      → PipelineContext 记录        │
  │   3. cleanup IPC:                   │
  │      - unlink /tmp/plugin_normalize.sock
  │      - close ShmChannel             │
  │                                    │
  │   4. if restarts < max_restarts:    │
  │      sleep(restart_delay_ms)        │
  │      launch(normalize) 再次         │
  │      → 创建新的 SHM + Socket       │
  │      → send init                   │
  │      → state = INITIALIZED          │
  │      → eventCb("normalize", INITIALIZED)
  │                                    │
  │   [下次 run()，重新构建含有normalize的图]
```

---

## 9. 错误码与日志约定

### 9.1 错误码枚举

```cpp
// include/common/ErrorCode.h
enum class ErrorCode : int {
    // 通用 (0-99)
    SUCCESS          = 0,
    UNKNOWN          = 1,
    NOT_IMPLEMENTED  = 2,

    // 配置 (100-199)
    CONFIG_NOT_FOUND       = 100,
    CONFIG_PARSE_ERROR     = 101,
    CONFIG_INVALID_FILTER  = 102,
    CONFIG_CYCLE_DETECTED  = 103,

    // 进程管理 (200-299)
    PROCESS_LAUNCH_FAILED    = 200,
    PROCESS_CRASHED          = 201,
    PROCESS_TIMEOUT          = 202,
    PROCESS_CONNECT_FAILED   = 203,
    PROCESS_RESTART_EXCEEDED = 204,

    // 插件加载 (300-399)
    PLUGIN_LOAD_FAILED       = 300,
    PLUGIN_VERSION_MISMATCH  = 301,
    PLUGIN_SYMBOL_NOT_FOUND  = 302,
    PLUGIN_CREATE_FAILED     = 303,
    PLUGIN_INIT_FAILED       = 304,

    // IPC (400-499)
    SHM_CREATE_FAILED    = 400,
    SHM_OPEN_FAILED      = 401,
    SHM_WRITE_OVERFLOW   = 402,
    SOCKET_CONNECT_FAILED= 403,
    SOCKET_BIND_FAILED   = 404,
    MESSAGE_SEND_FAILED  = 405,
    MESSAGE_RECV_FAILED  = 406,
};
```

### 9.2 日志约定

使用 `Poco::Logger`（或简化版的宏封装）：

```cpp
// include/common/Logger.h
#include <Poco/Logger.h>
#include <Poco/Message.h>

#define LOG_DEBUG(msg)   Poco::Logger::get("PluginPipeline").debug(msg)
#define LOG_INFO(msg)    Poco::Logger::get("PluginPipeline").information(msg)
#define LOG_WARN(msg)    Poco::Logger::get("PluginPipeline").warning(msg)
#define LOG_ERROR(msg)   Poco::Logger::get("PluginPipeline").error(msg)

// 带前缀的日志 (标识是哪个 filter)
#define FILTER_LOG_INFO(name, msg) \
    LOG_INFO("[filter:" << (name) << "] " << (msg))
```

**日志格式：**

```
[2026-06-07 10:00:00.123] [I] [host] PipelineContext initialized, 4 filters loaded
[2026-06-07 10:00:00.234] [I] [host] launch decoder (PID=1234)
[2026-06-07 10:00:00.235] [I] [plugin:decoder] PluginLoader loaded libdecoder.so v1.0
[2026-06-07 10:00:05.456] [E] [host] normalize process crashed (signal 11), restarting...
```

---

## 附录：关键数据结构内存布局总结

| 结构 | 大小 | 位置 |
|------|------|------|
| `ShmHeader` | 256 bytes | SHM 区域起始 |
| SHM Data In | 8 MB | SHM 区域 + 256 |
| SHM Data Out | 8 MB | SHM 区域 + 256 + 8MB |
| `Message` 编码 | 9 + payload_len bytes | UDS 流 |
| `Context` 序列化 | 动态 | SHM Data In / Out 区域 |
| `PluginVersion` | 8 bytes | `.so` 只读数据段 |
