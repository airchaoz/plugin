# 模块依赖图 (Module Dependency Map)

> 日期：2026-06-07
> 源文档：`docs/MODULE-DESIGN.md` §1, §7, §8

---

## 模块划分

| 模块 | 目录 | 链接目标 | 说明 |
|------|------|---------|------|
| `common` | `include/common/` | host + plugin_runtime | 共享类型、SHM 封装、消息协议 |
| `host` | `src/host/` | host 可执行文件 | 编排、进程管理、Taskflow 集成 |
| `plugin_runtime` | `src/plugin_runtime/` | plugin_process 可执行文件 | 子进程入口、消息循环、插件加载 |
| `plugin` | `include/plugin/` | 插件 `.so` | 插件基类、版本、工厂宏 |

## 模块职责

| 组件 | 所属模块 | 职责 |
|------|---------|------|
| `Context` | common | Taskflow 节点间传递的数据载体，可序列化/反序列化到 SharedMemory |
| `ShmChannel` | common | 封装 `Poco::SharedMemory`，提供固定布局的读/写操作 |
| `Message` | common | UDS 消息格式定义和序列化 |
| `PluginProcessManager` | host | 管理所有 filter 子进程的创建、监控、重启、终止 |
| `ShmProxy` | host | 每个 Taskflow 节点对应一个，封装一次 SHM 读写 + 消息交互 |
| `PipelineContext` | host | 承上启下：读取配置 → 初始化 ProcessManager → 构建 Taskflow 图 → 执行 → 返回结果 |
| `GraphBuilder` | host | 将 `PipelineConfig` 描述的 filter + edges 转换为可执行的 Taskflow 图 |
| `PluginRuntime` | plugin_runtime | 每个 filter 子进程的入口主循环：加载 `.so` → 等待消息 → 读写 SHM → 调用 filter → 回复 |
| `PluginLoader` | plugin_runtime | 封装 POCO `ClassLoader`，加载单个 `.so`，校验版本 |
| `FilterPlugin` | plugin | 所有插件必须实现的抽象接口，VTable 布局构成 ABI 的一部分 |
| `PluginVersion` | plugin | 版本类型定义及兼容性检查 |
| `PluginState` | plugin | 进程状态枚举 |
| `PluginFactory` | plugin | 工厂宏：`DECLARE_FILTER_PLUGIN` / `IMPLEMENT_FILTER_PLUGIN` |

## 模块依赖关系

```mermaid
graph TD
    subgraph ThirdParty["3rd Party"]
        POCO[Poco: Foundation, Net, Util]
        TF[taskflow]
    end

    subgraph Common["common::"]
        Context
        ShmChannel
        Message
    end

    subgraph Host["host::"]
        PipelineCtx[PipelineContext]
        ProcMgr[PluginProcessManager]
        ShmProxy
        GraphB[GraphBuilder]
    end

    subgraph Runtime["plugin_runtime::"]
        PluginRuntime
        PluginLoader
    end

    subgraph Plugin["plugin::"]
        FilterPlugin
        PluginVersion
        PluginFactory
    end

    POCO --> Common
    TF --> Host
    Common --> Host
    Common --> Runtime
    Host --> Runtime
    Runtime --> Plugin
```

## 编译单元链接关系

```mermaid
graph LR
    subgraph HostExe["host 可执行文件"]
        HOST_SRC[src/host/*.cpp]
        COMMON_SRC1[src/common/*.cpp]
        POCO_LIB1[Poco::Foundation / Net / Util]
        TF_LIB[Taskflow]
    end

    subgraph PluginProcExe["plugin_process 可执行文件"]
        RUNTIME_SRC[src/plugin_runtime/*.cpp]
        COMMON_SRC2[src/common/*.cpp]
        POCO_LIB2[Poco::Foundation / Net]
    end

    subgraph PluginSO["插件 .so"]
        PLUGIN_SRC[plugins/*/Plugin.cpp]
        POCO_LIB3[Poco::Foundation]
    end
```

- **host 可执行文件**: 自身 `src/host/*.cpp` + 依赖 `src/common/*.cpp` + 链接 Poco::Foundation, Poco::Net, Poco::Util, Taskflow
- **plugin_process 可执行文件**: 自身 `src/plugin_runtime/*.cpp` + 依赖 `src/common/*.cpp` + 链接 Poco::Foundation, Poco::Net
- **插件 .so**: 自身 `plugins/*/Plugin.cpp` + 链接 Poco::Foundation（编译时仅引用接口头文件，运行时由 ClassLoader 加载）

## 关键流程时序

### 系统启动完整时序

```mermaid
sequenceDiagram
    participant H as Host
    participant PD as PluginProcess(decoder)
    participant PN as PluginProcess(normalize)

    Note over H: PipelineContext::initialize()
    Note over H: PluginProcessManager::startAll()

    H->>PD: Poco::Process::launch(decoder)
    Note over H: create ShmChannel(/plugin_decoder_shm)
    Note over H: connect /tmp/plugin_decoder.sock
    Note over PD: setupIpc(): open ShmChannel, listen socket
    PD-->>H: accept connection
    H->>PD: send init (config payload)
    Note over PD: PluginLoader::load(libdecoder.so)
    Note over PD: decoder->initialize(config)
    PD-->>H: done
    Note over H: state = INITIALIZED

    H->>PN: Poco::Process::launch(normalize)
    Note over H,PN: ... (同 decoder)

    Note over H: PipelineContext::run(input)
    Note over H: buildGraph()

    Note over H: Taskflow Execute:
    H->>PD: shmWrite(input) → send(exec)
    Note over PD: shmRead() → process() → shmWrite()
    PD-->>H: done → shmRead()

    H->>PN: shmWrite(decoder output) → send(exec)
    Note over PN: ... (同 decoder)

    Note over H: PipelineContext::shutdown()
    H->>PD: send shutdown
    H->>PN: send shutdown
    PD-->>H: exit(0)
    PN-->>H: exit(0)
```

### 进程崩溃恢复时序

```mermaid
sequenceDiagram
    participant H as Host
    participant PN as PluginProcess(normalize)

    H->>PN: exec → normalize
    Note over PN: SIGSEGV
    Note over H: recv() 超时 (timeout=5000ms), Socket 断开
    PN-->>H: process exited (exit code = -9)

    Note over H: PluginProcessManager::monitor 检测到进程退出
    Note over H: 1. state = ERROR
    Note over H: 2. eventCb("normalize", ERROR) → PipelineContext 记录
    Note over H: 3. cleanup IPC: unlink socket, close ShmChannel
    Note over H: 4. if restarts < max_restarts: sleep → launch(normalize) 再次

    H->>PN: launch → 创建新的 SHM + Socket
    H->>PN: send init
    Note over H: state = INITIALIZED
    Note over H: eventCb("normalize", INITIALIZED)
    Note over H: 下次 run() 重新构建含有 normalize 的图
```

---

## 层间引用

| 引用 | 说明 |
|------|------|
| 见 [MODULE-common.md](MODULE-common.md) | Common 模块详细设计 |
| 见 [MODULE-host.md](MODULE-host.md) | Host 模块详细设计 |
| 见 [MODULE-runtime.md](MODULE-runtime.md) | Plugin Runtime 模块详细设计 |
| 见 [MODULE-plugin.md](MODULE-plugin.md) | Plugin 接口模块详细设计 |
| 见 [IPC.md](../data/protocol/IPC.md) | SHM 布局协议定义 |
| 见 [MESSAGE.md](../data/protocol/MESSAGE.md) | 消息协议定义 |
| 见 [CONFIG.md](../../3-reference/operations/CONFIG.md) | 错误码与日志约定 |
