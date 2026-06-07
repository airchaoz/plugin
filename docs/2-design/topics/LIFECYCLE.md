# Plugin Lifecycle

> 设计层文档。插件生命周期状态机和核心接口定义。完整实现见 [PluginRuntime.cpp](../../3-reference/implementation/src/plugin_runtime/PluginRuntime.cpp) 和 [FilterPlugin.cpp](../../3-reference/implementation/src/plugins/).

## State Machine

```mermaid
stateDiagram-v2
    direction TB
    [*] --> CREATED: 子进程启动
    CREATED --> LOADED: loadPlugin()
    CREATED --> ERROR: version check fail<br/>或 create fail
    LOADED --> INITIALIZED: initialize()
    LOADED --> ERROR: exception
    INITIALIZED --> RUNNING: process()
    INITIALIZED --> ERROR: exception
    RUNNING --> FINALIZED: finalize() / shutdown
    RUNNING --> ERROR: exception 或 crash
    FINALIZED --> TERMINATED: 子进程退出
    ERROR --> FINALIZED: finalize()
    ERROR --> TERMINATED: 子进程退出
```

## State Definitions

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
```

## Host-side State Snapshot

```cpp
struct FilterProcess {
    std::string name;
    std::string libPath;
    Poco::ProcessHandle handle;
    PluginState state;
    std::string lastError;
    std::unique_ptr<Poco::SharedMemory> shm;
    std::unique_ptr<Poco::Net::LocalSocket> socket;
};
```

## Plugin Interface

```cpp
class FilterPlugin {
public:
    virtual ~FilterPlugin() = default;

    /// 初始化：分配资源，加载配置
    virtual void initialize(const std::string& config) = 0;

    /// 核心过滤逻辑
    virtual void process(Context& ctx) = 0;

    /// 清理：释放资源
    virtual void finalize() = 0;

    /// 可选：输入/输出声明
    virtual std::vector<std::string> inputs() const  { return {}; }
    virtual std::vector<std::string> outputs() const { return {}; }
};
```

## Lifecycle Sequence

1. Host launches child process via `Poco::Process::launch`
2. Child `PluginRuntime` starts → state = CREATED
3. `loadPlugin()` → POCO ClassLoader loads `.so` → state = LOADED
4. `initialize(config)` → plugin allocates resources → state = INITIALIZED
5. Repeated `process(ctx)` calls via SHM+UDS → state = RUNNING
6. `finalize()` → plugin releases resources → state = FINALIZED
7. Child exits → state = TERMINATED
8. Any exception at any stage → state = ERROR → optional recovery

## Related

- 概念描述见 [SYSTEM.md](../../1-concept/architecture/SYSTEM.md) §5
- 进程管理见 [ISOLATION.md](./ISOLATION.md)
