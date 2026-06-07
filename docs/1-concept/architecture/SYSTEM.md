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

```mermaid
graph TB
    subgraph Host["Host Process (Taskflow Orchestrator)"]
        subgraph TF["Taskflow Graph"]
            direction LR
            SP1["ShmProxy (decoder)"]
            SP2["ShmProxy (normalize)"]
            SP3["ShmProxy (encoder)"]
            SP1 --> SP2
            SP1 --> SP3
        end
        subgraph PPM["PluginProcessManager"]
            direction LR
            D1["decoder (PID 1234)<br/>Socket: A / SHM: /shm1"]
            N1["normalize (PID 1235)<br/>Socket: B / SHM: /shm2"]
            E1["encoder (PID 1236)<br/>Socket: C / SHM: /shm3"]
        end
    end

    D1 -.->|Poco::Process::launch| DP["Plugin Process (decoder)<br/>PluginRuntime<br/>decoder.so"]
    N1 -.->|Poco::Process::launch| NP["Plugin Process (normalize)<br/>PluginRuntime<br/>norm.so"]
    E1 -.->|Poco::Process::launch| EP["Plugin Process (encoder)<br/>PluginRuntime<br/>encoder.so"]
```

### 2.2 资源命名约定

每个 filter 进程独占一套 IPC 资源，命名规则统一：

| 资源 | 命名模式 | 示例 |
|------|---------|------|
| 共享内存 | `/plugin_{name}_shm` | `/plugin_decoder_shm` |
| Local Socket | `/tmp/plugin_{name}.sock` | `/tmp/plugin_decoder.sock` |

### 2.3 数据流时序

```mermaid
sequenceDiagram
    participant Host
    participant Plugin as Plugin Process (decoder)

    Note over Host: Taskflow "decoder" Node 触发
    Host->>Host: ShmProxy::process(decoder)
    Host->>Host: 写输入到 SHM /plugin_decoder_shm
    Host-->>Plugin: send("exec") via UDS
    Plugin->>Plugin: recv() 阻塞 → 收到 "exec"
    Plugin->>Plugin: 从 SHM 读取输入
    Plugin->>Plugin: decoder.process(ctx)
    Plugin->>Plugin: 写结果到 SHM
    Plugin-->>Host: send("done") via UDS
    Host->>Host: recv() 收到 "done" = 同步完成
    Host->>Host: 从 SHM 读取输出
    Note over Host: Taskflow "normalize" 与 "analyze" 并行触发
    Note over Host,Plugin: normalize 与 analyze 进程物理并行执行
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

每个 `.so` 通过 `extern "C"` 导出版本和名称符号。版本由 major/minor 组成：

- **major**：ABI 不兼容变更时递增
- **minor**：向后兼容扩展时递增

兼容性规则：`host.major == plugin.major && host.minor >= plugin.minor`

### 3.2 导出符号约定

每个插件 `.so` 导出 `PLUGIN_API_VERSION`（PluginVersion 结构体）和 `PLUGIN_NAME`（字符串常量）两个符号，宿主在加载时通过符号查找进行版本校验。

### 3.3 版本校验流程

```mermaid
flowchart TB
    Start["PluginRuntime::loadPlugin(libdecoder.so)"]
    Load["ClassLoader::load() → 加载动态库"]
    ReadVer["读取 PLUGIN_API_VERSION 符号"]
    CheckExist{符号是否存在？}
    Reject["拒绝加载, 上报错误"]
    CheckCompat{compatible host_version plugin_version ?}
    ReadName["读取 PLUGIN_NAME 符号"]
    CheckName{是否与预期名称匹配？}
    Create["ClassLoader::create() → 创建插件实例"]
    CheckCreate{创建成功？}
    ReportError["上报错误给 Host"]
    Success["插件加载成功"]

    Start --> Load --> ReadVer --> CheckExist
    CheckExist -- 否 --> Reject
    CheckExist -- 是 --> CheckCompat
    CheckCompat -- 不兼容 --> Reject
    CheckCompat -- 兼容 --> ReadName --> CheckName
    CheckName -- 不匹配 --> Reject
    CheckName -- 匹配 --> Create --> CheckCreate
    CheckCreate -- 失败 --> ReportError
    CheckCreate -- 成功 --> Success
```

---

## 4. 动态库加载机制

### 4.1 POCO ClassLoader 封装

`PluginLoader` 封装 POCO 的 `ClassLoader<FilterPlugin>`，每个子进程只加载**一个** `.so`，无需维护多插件注册表。子进程通过 `--name` 和 `--lib` 参数指定要加载的插件。

### 4.2 子进程启动参数

Host 为每个 filter 启动一个子进程，参数格式：

```
./bin/plugin_process \
    --name decoder \
    --lib plugins/libdecoder.so \
    --config '{"type":"base64"}'
```

- `--name`: filter 标识符，决定 IPC 资源命名
- `--lib`: 要加载的 `.so` 路径
- `--config`: 初始化配置 JSON

---

## 5. 插件生命周期管理

### 5.1 状态机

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

### 5.2 状态定义

插件实例在其生命周期中经历以下状态：

- **CREATED**：子进程已启动，.so 尚未加载
- **LOADED**：.so 加载完毕，实例已创建
- **INITIALIZED**：初始化调用成功
- **RUNNING**：核心处理可被重复调用
- **FINALIZED**：清理完成
- **TERMINATED**：子进程已退出
- **ERROR**：任意阶段异常或进程崩溃

Host 端维护每个子进程的状态快照（名称、库路径、进程句柄、状态、错误信息及 IPC 资源）。

> 完整的状态枚举定义和 `FilterPlugin` 接口签名见 [LIFECYCLE.md](../../2-design/topics/LIFECYCLE.md)。

---

## 6. 进程间通讯

### 6.1 双通道设计

| 通道 | 用途 | POCO 组件 | 特点 |
|------|------|-----------|------|
| **Shared Memory** | 海量数据交换 | `Poco::SharedMemory` | mmap 映射，零拷贝，每 filter 独占 |
| **Local Socket** | 控制指令/状态上报 | `Poco::Net::LocalSocket` | Unix Domain Socket，可靠有序，每 filter 独占 |

每个 filter 拥有**独占的** SHM + Socket，无需消息路由。

### 6.2 共享内存布局

```mermaid
graph TB
    subgraph SHM["Shared Memory Region Layout (per filter)"]
        HB["Header Block (固定大小 256 字节)<br/>────────────────────────────<br/>magic: 0x504C5547 ('PLUG')<br/>version: SHM 布局版本号<br/>data_in_offset: 输入数据偏移<br/>data_in_size: 输入数据大小<br/>data_out_offset: 输出数据偏移<br/>data_out_size: 输出数据大小<br/>status: 'ready'/'processing'/'done'<br/>reserved: 填充到 224 字节"]
        DB["Data Block (动态大小，由 SHM 总大小决定)<br/>────────────────────────────<br/>Data In (input_data_offset ~ input_size)<br/>Data Out (output_data_offset ~ output_size)"]
        HB --> DB
    end
```

共享内存头部占 256 字节，包含魔数、布局版本号、输入/输出数据偏移量和大小、当前状态标志等字段，其后为动态大小的数据区域。

### 6.3 控制消息协议（Local Socket）

基于 `Poco::Net::LocalSocket` 的简单 JSON 文本协议：

消息字段包含 `type`（指令类型）、`seq`（序列号）、`payload`（负载），指令类型包括 `init`、`exec`、`done`、`error`、`shutdown`。

交互序列如下：

```mermaid
sequenceDiagram
    participant Host
    participant Plugin as Plugin (decoder)

    Note over Host,Plugin: 初始化阶段
    Host->>Plugin: {"type":"init", "seq":1, "payload":{"type":"base64"}}
    Plugin->>Host: {"type":"done", "seq":1}

    Note over Host,Plugin: 执行阶段 (每次 process 调用)
    Host->>Plugin: {"type":"exec", "seq":2}
    Plugin->>Host: {"type":"done", "seq":2}
    Note right of Plugin: 成功
    Host->>Plugin: {"type":"exec", "seq":3}
    Plugin->>Host: {"type":"error","seq":3,"payload":{"msg":"..."}}
    Note right of Plugin: 异常

    Note over Host,Plugin: 终止
    Host->>Plugin: {"type":"shutdown"}
    Note over Plugin: 进程退出
```

### 6.4 同步机制：UDS 兼任消息通道与同步原语

UDS 的 `recv()` 本身是阻塞调用，天然具备同步语义，无需独立的 NamedEvent。Host 写 SHM 后通过 `send("exec")` 发送指令并隐式通知插件；插件完成后通过 `send("done")` 回复并隐式同步回 Host。

```mermaid
sequenceDiagram
    participant Host
    participant Plugin as Plugin 端

    Note over Host: 1. shmWrite(data) → 数据就绪
    Host->>Plugin: 2. send("exec") → 发送指令 + 隐式同步信号
    Note over Host: 3. recv() 阻塞等待
    Plugin->>Plugin: recv() → 收到 "exec" = 数据就绪 + 指令到达
    Plugin->>Plugin: 4. shmRead(input)
    Plugin->>Plugin: 5. process()
    Plugin->>Plugin: 6. shmWrite(output)
    Plugin->>Host: 7. send("done") → 回复 + 隐式同步信号
    Note over Host: 8. shmRead(result)
```

---

## 7. 异常与进程隔离

### 7.1 进程级隔离

每个 filter 在独立子进程中运行，**任一进程崩溃不影响其他进程**：

```mermaid
sequenceDiagram
    participant Host
    participant N as normalize 进程
    participant A as analyze 进程

    Host->>N: exec → normalize
    Host->>A: exec → analyze
    N->>N: SIGSEGV (崩溃)
    Note over Host: UDS recv() 超时<br/>Socket 断开
    A->>A: process() 正常
    A->>Host: send("done")
    Host->>Host: PluginProcessManager::onProcessCrashed("normalize")
    Note over Host: 记录错误日志<br/>标记 normalize Node = ERROR<br/>重启 normalize 子进程<br/>Taskflow 继续: analyze 正常完成
    Note over Host,A: decoder → (normalize:ERROR, analyze:OK) → encoder
```

**隔离效果对比：**

| 场景 | 单进程方案 | 多子进程方案 |
|------|-----------|-------------|
| normalize 崩溃 | 所有插件全挂 | 仅 normalize 失败，analyze 不受影响 |
| analyze 死循环 | 阻塞所有后续节点 | 仅 analyze 超时，normalize 正常 |
| 并行分支执行 | 伪并行（单进程排队） | 真实 OS 级并行 |

### 7.2 进程监控与自愈

`PluginProcessManager` 监控所有子进程生命周期。每个子进程退出时通过 `Poco::ProcessHandle` 获取退出码，非零退出码或 Socket 意外断开判定为崩溃，记录日志并可选重启。重启策略可配置（最大重试次数、重试延迟）。

> 完整的 `PluginProcessManager` 接口定义见 [ISOLATION.md](../../2-design/topics/ISOLATION.md)。

### 7.3 超时机制

Host 端为每个 filter 配置超时参数（默认 5 秒）和最大重试次数。超时后 Taskflow 节点标记为 `ERROR`，可选择跳过或终止整条管道。

### 7.4 插件内异常隔离

在每个子进程内部，`PluginRuntime` 对 `process()` 调用包裹 try-catch，捕获所有 C++ 异常及非 C++ 异常，通过 socket 向 Host 上报错误信息，子进程自身继续运行或按指令退出。

---

## 8. Taskflow 集成

> **图构建详细设计** 见 `docs/graph/CONSTRUCTION.md`，`MODULE-DESIGN.md §6` 包含 GraphBuilder 类的完整定义。

### 8.1 节点封装

每个 Taskflow 节点对应一个 `ShmProxy` 实例，它与且仅与一个 filter 子进程通过 SHM + Socket 通信。所有 `ShmProxy` 共享同一个 `PluginProcessManager` 实例。

Filter pipeline 的拓扑通过 JSON 配置文件描述：`filters` 列表声明所有过滤节点（名称、库路径、配置），`edges` 列表声明节点间的依赖关系。

### 8.2 物理并行示例

```mermaid
gantt
    title 物理并行执行
    dateFormat  YYYY-MM-DD
    axisFormat  %b %d

    section decoder进程
    decoder           :a1, 2024-01-01, 1d
    section normalize进程
    normalize         :a2, after a1, 1d
    section analyze进程
    analyze           :a3, after a1, 1.6d
    section encoder进程
    encoder           :a4, after a2, 1d
```

←── normalize 与 analyze 真实物理并行 ──→

### 8.3 上下文传播

`Context` 是引用计数的共享对象（`shared_ptr`），在 Taskflow 各节点间传递。每个 `ShmProxy::process()` 读取并写入同一个 `Context` 实例，Taskflow 执行引擎确保依赖顺序正确。

---

## 9. 项目结构

```mermaid
mindmap
  root((plugin/))
    CMakeLists.txt
    conanfile.txt
    config
      pipeline.json
    include
      plugin
        FilterPlugin.h
        PluginVersion.h
        PluginFactory.h
        PluginState.h
      host
        ShmProxy.h
        PluginProcessManager.h
        ShmChannel.h
        MessageClient.h
      plugin_runtime
        PluginRuntime.h
        PluginLoader.h
        MessageServer.h
    src
      host
        main.cpp
        ShmProxy.cpp
        PluginProcessManager.cpp
        ShmChannel.cpp
        MessageClient.cpp
      plugin_runtime
        main.cpp
        PluginRuntime.cpp
        PluginLoader.cpp
        MessageServer.cpp
    plugins
      CMakeLists.txt
      decoder
        CMakeLists.txt
        DecoderPlugin.cpp
      normalize
        CMakeLists.txt
        NormalizePlugin.cpp
      analyze
        CMakeLists.txt
        AnalyzePlugin.cpp
      encoder
        CMakeLists.txt
        EncoderPlugin.cpp
    tests
      CMakeLists.txt
      test_shm_channel.cpp
      test_plugin_loader.cpp
      test_pipeline_integration.cpp
    docs
      PLUGIN-SYSTEM-DESIGN.md
```

**关键变化说明：**

- `PluginRegistry` → `PluginLoader`：不再维护多插件注册表，只加载一个 `.so`
- `plugin_runtime/main.cpp` 是所有 filter 子进程的**同一个入口**，通过 `--name` 和 `--lib` 参数区分
- 每个 filter 子进程只链接自己的 `.so` 和 runtime 库，轻量启动

---

## 10. 构建系统

### 10.1 依赖管理

通过 Conan 管理外部依赖：`poco/1.13.3`（Foundation、Net、Util 组件）、`taskflow/3.7.0`。POCO 以静态库形式链接。

### 10.2 CMake 构建

项目顶层 CMakeLists.txt 声明 CMake ≥3.22、C++17 标准，通过 `find_package` 引入 Poco 和 Taskflow，组织 `src/host`、`src/plugin_runtime`、`plugins`、`tests` 四个子目录。

### 10.3 构建与运行

配置阶段执行 `conan install` 和 `cmake --preset conan-default`，构建阶段执行 `cmake --build build`。运行宿主程序时自动按 `--name`/`--lib` 参数启动各 filter 子进程。

> 详细构建命令见 [BUILD.md](../../3-reference/build/BUILD.md)。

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
  Host 启动各 filter 子进程，管道完整执行

场景 2: 进程崩溃隔离
  手动 SIGKILL normalize 进程 → Host 检测退出码 → normalize 标记 ERROR
  → analyze 正常完成 → 管道继续执行

场景 3: 物理并行验证
  ps 可见 normalize 与 analyze 两个进程同时存在
```

---

## 13. 后续可扩展方向

- **热插拔**：运行时替换单个 filter 的子进程，无需重启整条管道
- **动态图重配置**：根据运行时指标调整 pipeline 拓扑
- **资源限制**：cgroup 限制每个子进程的 CPU/内存
- **监控指标**：Prometheus 导出每个 filter 的处理延迟和吞吐量
