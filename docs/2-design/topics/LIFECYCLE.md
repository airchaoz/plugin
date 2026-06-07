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

`FilterProcess` 结构体定义见 [MODULE-host.md](../modules/MODULE-host.md) §3.1。

## Plugin Interface

`FilterPlugin` 基类声明见 [MODULE-plugin.md](../modules/MODULE-plugin.md) §5.1。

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
- PluginState 枚举和 FilterPlugin 接口见 [MODULE-plugin.md](../modules/MODULE-plugin.md)
- FilterProcess 结构体见 [MODULE-host.md](../modules/MODULE-host.md) §3.1
- 完整实现见 [PluginRuntime.cpp](../../3-reference/implementation/src/plugin_runtime/PluginRuntime.cpp)
