# Host 模块设计

> 源文档：`docs/MODULE-DESIGN.md` §3
> 完整实现见 [src/host/](../../3-reference/implementation/src/host/)

---

## 3.1 PluginProcessManager — 子进程池管理器

**文件：** `include/host/PluginProcessManager.h`

**职责：** 管理所有 filter 子进程的创建、监控、重启、终止。全局唯一实例。

### 数据结构定义

```cpp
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
```

### 类声明

```cpp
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

### 关键流程：`startAll()`（伪代码）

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

### 异常处理

| 场景 | 行为 |
|------|------|
| 子进程启动失败 | 状态 = ERROR, 回调通知 PipelineContext |
| 子进程启动后连接超时 | kill 子进程, 清理 SHM/Socket, 状态 = ERROR |
| 运行时子进程崩溃 | 异步监控线程检测到, 状态 = ERROR, 可选重启 |
| 子进程重启超限 | 不再重启, 保持 ERROR, 等待人工干预 |

---

## 3.2 ShmProxy — Taskflow 节点代理

**文件：** `include/host/ShmProxy.h`

**职责：** 每个 Taskflow 图的节点对应一个 ShmProxy。封装一次 SHM 读写 + 消息交互。被 Taskflow 的 task 调用。

### 数据结构定义

```cpp
struct ShmProxyConfig {
    std::chrono::milliseconds timeout{5000};
    int max_retries{0};
};
```

### 类声明

```cpp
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

### 关键算法：`process()`（伪代码）

```
process(ctx):
  1. 检查对应子进程是否存活
     - 若不在运行, ctx.setError(filterName_, "process not running"), return

  2. 序列化 Context 到 SHM
     - 获取 ShmChannel
     - serializeContext(ctx) → shm.writeInput(serialized)

  3. 发送 exec 指令 (通过 UDS)
     - ms.send({MessageType::EXEC, ++seq_, ""})

  4. 等待响应 (带超时)
     - 若收到 DONE: shm.readOutput() → deserializeContext → mergeContext(ctx, result)
     - 若收到 ERROR: ctx.setError(filterName_, payload)
     - 若超时: ctx.setError(filterName_, "timeout"), 可选重试
```

**合并策略 `mergeContext()`：**
- 输出 Context 中的 key 覆盖到当前 ctx
- 错误信息追加到当前 ctx 的 errors_
- trace_ 记录 filterName_

---

## 3.3 PipelineContext — 管道编排上下文

**文件：** `include/host/PipelineContext.h`

**职责：** 承上启下：读取配置 → 初始化 ProcessManager → 构建 Taskflow 图 → 执行 → 返回结果。

> **图构建细节**（`buildGraph()` 内部逻辑、节点创建、依赖连接、Context 传递、环检测、错误传播、动态重建）详见 `docs/graph/CONSTRUCTION.md`。

### 数据结构定义

```cpp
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
```

### 类声明

```cpp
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

### 关键流程：`run()`（伪代码）

```
run(input):
  1. 构建 Taskflow 图 (首次或配置变化时)
     buildGraph()

  2. 共享 Context (引用计数)
     ctx = make_shared<Context>(move(input))

  3. 执行
     executor_.run(taskflow_, [ctx](){}).wait()

  4. 返回结果
     return *ctx
```

### 关键流程：`buildGraph()`（伪代码）

```
buildGraph():
  1. 清空 taskflow_ 和 proxies_
  2. 为每个 FilterDef 创建 ShmProxy
  3. 为每个 ShmProxy 创建 tf::Task (通过 lambda 调用 process)
  4. 根据 edges 设置 precede 依赖关系
```

---

## 3.4 Host 主流程

**文件：** `src/host/main.cpp`

**职责：** 入口，解析命令行参数，初始化 PipelineContext，执行。

简要流程：
1. 解析命令行参数 `--config`（配置文件路径）和 `--input`（输入数据路径，可选）
2. 加载配置，创建 `PipelineContext`
3. 调用 `initialize()` 启动所有 filter 子进程
4. 准备 `Context` 输入数据
5. 调用 `run()` 执行管道
6. 输出结果（从 Context 中读取 `encoder_output`）
7. 调用 `shutdown()` 清理

> 完整实现见 [main.cpp](../../3-reference/implementation/src/host/main.cpp)

---

## 层间引用

| 引用 | 说明 |
|------|------|
| 见 [MODULE-MAP.md](MODULE-MAP.md) | 模块依赖关系与流程时序 |
| 见 [MODULE-common.md](MODULE-common.md) | Common 模块（Context, ShmChannel, Message） |
| 见 [CONSTRUCTION.md](../topics/CONSTRUCTION.md) | Taskflow DAG 图构建逻辑 |
| 见 [ISOLATION.md](../topics/ISOLATION.md) | 进程隔离、超时机制、故障恢复 |
