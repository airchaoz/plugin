# Taskflow 图构建逻辑

> **分层位置：** 本文是 `PLUGIN-SYSTEM-DESIGN.md §8` 和 `MODULE-DESIGN.md §6` 的深化，聚焦 DAG 图构建这一单一职责。
>
> **前置阅读：** 建议先阅读 `PLUGIN-SYSTEM-DESIGN.md §2`（系统架构）和 `MODULE-DESIGN.md §3.2`（ShmProxy）。

---

## 1. 概述

### 1.1 什么是图构建

图构建（Graph Construction）是将**管道配置**（一组 filter 和它们的依赖关系）转化为 **Taskflow 可执行 DAG** 的过程。这是 Host 进程编排所有子进程的核心环节。

```
PipelineConfig              Taskflow DAG
┌──────────────┐           ┌──────────────────┐
│ filters:     │           │  input_node       │
│   decoder    │  build()  │     │             │
│   normalize  │ ────────► │  ┌─┴──────────┐   │
│   analyze    │           │  │ ShmProxy   │   │
│   encoder    │           │  │ (decoder)  │   │
│ edges:       │           │  └──┬──┬──────┘   │
│   d→n, d→a  │           │     │  │          │
│   n→e, a→e  │           │  ┌──▼  ▼──┐      │
└──────────────┘           │  │ norm │ana│     │
                           │  └──┬──┬──┘      │
                           │     │  │         │
                           │  ┌──▼──▼──┐     │
                           │  │ enc    │      │
                           │  └──┬─────┘     │
                           │     │           │
                           │  output_node    │
                           └──────────────────┘
```

### 1.2 在系统中的位置

```
PipelineContext                  GraphBuilder                  PluginProcessManager
  run()                            build()                        getSocket()
  buildGraph() ───────────► 转换 config → Taskflow ───依赖──►     getShmChannel()
    │                                                                  │
    ▼                                                                  ▼
  tf::Executor.run(taskflow) ───── 每个 ShmProxy 节点通过 UDS + SHM 与子进程通信
```

- **GraphBuilder** 负责图构建（本文核心）
- **PipelineContext** 负责图生命周期（构建→执行→重建）
- **ShmProxy** 是图中每个节点的执行单元，与子进程一对一通信

### 1.3 组件依赖关系

| 组件 | 所在文档 | 与图构建的关系 |
|------|---------|--------------|
| `PipelineConfig` | `MODULE-DESIGN.md §3.3` | 图构建的输入数据 |
| `GraphBuilder` | `MODULE-DESIGN.md §6.1` | 图构建的执行者 |
| `ShmProxy` | `MODULE-DESIGN.md §3.2`, `PLUGIN-SYSTEM-DESIGN.md §8.1` | 图中每个节点的执行单元 |
| `PipelineContext` | `MODULE-DESIGN.md §3.3` | 图的拥有者和生命周期管理者 |
| `PluginProcessManager` | `MODULE-DESIGN.md §3.1` | 提供 ShmProxy 所需的 IPC 通道 |

---

## 2. 配置模型：PipelineConfig

### 2.1 Filter 定义

每个 filter 对应 DAG 中的一个**节点**：

```cpp
struct FilterDef {
    std::string name;     // 唯一标识，同时也是 IPC 资源命名依据
    std::string libPath;  // .so 路径
    std::string config;   // 初始化配置 JSON
};
```

> 详见 `MODULE-DESIGN.md §3.1`

### 2.2 Edge 依赖

每个 edge 对应 DAG 中的一条**有向边**：

```cpp
struct Edge {
    std::string from;  // 前置 filter 名称
    std::string to;    // 后置 filter 名称
};
```

语义：`from` 完成之后 `to` 才能开始。

### 2.3 完整配置

```json
{
  "filters": [
    {"name": "decoder",   "lib": "libdecoder.so",   "config": {"type": "base64"}},
    {"name": "normalize", "lib": "libnorm.so",      "config": {"scale": 1.0}},
    {"name": "analyze",   "lib": "libanalyze.so",   "config": {}},
    {"name": "encoder",   "lib": "libencoder.so",   "config": {"format": "json"}}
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

与 `PLUGIN-SYSTEM-DESIGN.md §8.2` 的示例一致。

### 2.4 图模型约束

1. **无环**：DAG 不允许有环。构建时会进行环检测（见 §3.5）
2. **名称唯一**：所有 filter 的 `name` 必须唯一
3. **单源/单汇**：不强制要求单入度/出度节点，但可以有多个源节点（无前置）和多个汇节点（无后继）
4. **引用完整**：edges 中引用的 from/to 必须在 filters 中存在

---

## 3. GraphBuilder

### 3.1 类职责

```cpp
// include/host/GraphBuilder.h
class GraphBuilder {
public:
    GraphBuilder();

    // 构建图，返回 input_task 和 output_task（可选）
    std::pair<tf::Task, tf::Task> build(
        tf::Taskflow& taskflow,
        const std::vector<FilterDef>& filters,
        const std::vector<PipelineConfig::Edge>& edges,
        std::shared_ptr<Context> ctx,
        std::vector<std::unique_ptr<ShmProxy>>& shmProxies);

private:
    bool detectCycle(const std::vector<PipelineConfig::Edge>& edges);
};
```

> 参考 `MODULE-DESIGN.md §6.1` 的完整接口定义。

### 3.2 核心流程

```mermaid
flowchart TB
    Input["PipelineConfig<br/>(filters + edges)"] --> CheckCycle{"环检测"}
    CheckCycle -- 有环 --> Error["抛出异常<br/>CONFIG_CYCLE_DETECTED"]
    CheckCycle -- 无环 --> CreateShmProxy["为每个 filter<br/>创建 ShmProxy 实例"]
    CreateShmProxy --> WrapTask["将每个 ShmProxy<br/>包装为 tf::Task"]
    WrapTask --> CreateInput["创建 input_node<br/>(可选, 数据注入)"]
    CreateInput --> CreateOutput["创建 output_node<br/>(可选, 结果提取)"]
    CreateOutput --> WireEdges["根据 edges<br/>建立 precede() 关系"]
    WireEdges --> Done["构建完成<br/>返回 (input, output)"]
```

### 3.3 节点创建

每个 filter 创建一个 ShmProxy，再包装为 tf::Task：

```cpp
// GraphBuilder::build() 节点创建逻辑
std::pair<tf::Task, tf::Task> GraphBuilder::build(
    tf::Taskflow& taskflow,
    const std::vector<FilterDef>& filters,
    const std::vector<PipelineConfig::Edge>& edges,
    std::shared_ptr<Context> ctx,
    std::vector<std::unique_ptr<ShmProxy>>& shmProxies) {

    // 1. 环检测
    if (detectCycle(edges)) {
        throw std::runtime_error("cycle detected in pipeline edges");
    }

    // 2. 为每个 filter 创建 ShmProxy 并注册为 Task
    std::unordered_map<std::string, tf::Task> tasks;
    for (auto& filterDef : filters) {
        auto& proxy = shmProxies.emplace_back(
            std::make_unique<ShmProxy>(
                filterDef.name, *procMgr_, shmConfig_
            )
        );

        tasks[filterDef.name] = taskflow.emplace(
            [p = proxy.get(), ctx]() {
                p->process(*ctx);
            }
        );
    }

    // 3. 建立依赖关系
    for (auto& edge : edges) {
        tasks[edge.from].precede(tasks[edge.to]);
    }

    // 4. (可选) 添加 source / sink 节点
    // input_task: 在所有 filter 之前执行，注入数据
    // output_task: 在所有 filter 之后执行，提取结果
    // ...

    return {input_task, output_task};
}
```

**关键点：**

- 每个 `ShmProxy` 通过 lambda 捕获 `shared_ptr<Context>`，与图同生命周期
- ShmProxy 内部持有对 `PluginProcessManager` 的引用，通过 `getSocket()` / `getShmChannel()` 获取 IPC 通道
- `tf::Task` 是轻量句柄，`taskflow.emplace()` 返回后即可配置依赖

### 3.4 依赖连接

依赖连接是将 edges 映射为 Taskflow 的 `precede()` 调用：

```cpp
// edges → precede()
for (auto& edge : config_.edges) {
    tasks[edge.from].precede(tasks[edge.to]);
}
```

```mermaid
flowchart LR
    D["decoder"] --> N["normalize"]
    D --> A["analyze"]
    N --> E["encoder"]
    A --> E

    subgraph 对应关系
        direction LR
        E1["{from:decoder, to:normalize}"] --> P1["decoder.precede(normalize)"]
        E2["{from:decoder, to:analyze}"] --> P2["decoder.precede(analyze)"]
        E3["{from:normalize, to:encoder}"] --> P3["normalize.precede(encoder)"]
        E4["{from:analyze, to:encoder}"] --> P4["analyze.precede(encoder)"]
    end
```

### 3.5 环检测

Taskflow 本身不强制要求 DAG（可以执行包含环的图，但会死锁），因此 GraphBuilder 在构建前必须主动检测环：

```cpp
bool GraphBuilder::detectCycle(const std::vector<PipelineConfig::Edge>& edges) {
    // 构建邻接表和入度表
    std::unordered_map<std::string, std::vector<std::string>> adj;
    std::unordered_map<std::string, int> inDegree;

    for (auto& e : edges) {
        adj[e.from].push_back(e.to);
        inDegree[e.to]++;
        if (inDegree.find(e.from) == inDegree.end())
            inDegree[e.from] = 0;
    }

    // Kahn 拓扑排序
    std::queue<std::string> q;
    for (auto& [node, deg] : inDegree) {
        if (deg == 0) q.push(node);
    }

    int visited = 0;
    while (!q.empty()) {
        auto u = q.front(); q.pop();
        visited++;
        for (auto& v : adj[u]) {
            if (--inDegree[v] == 0) q.push(v);
        }
    }

    return visited != static_cast<int>(inDegree.size());
}
```

检测到环时，抛出 `CONFIG_CYCLE_DETECTED` 错误（错误码定义见 `MODULE-DESIGN.md §9.1`）。

### 3.6 输入/输出节点

PipelineContext 可以额外创建两个辅助节点：

```mermaid
flowchart TB
    subgraph Pipeline["完整 DAG"]
        IN["input_node<br/>(数据注入)"] --> D["decoder"]
        D --> N["normalize"]
        D --> A["analyze"]
        N --> E["encoder"]
        A --> E
        E --> OUT["output_node<br/>(结果提取)"]
    end
```

```cpp
// 创建 input_node
tf::Task inputTask = taskflow.emplace([ctx]() {
    // ctx 已由外部设置好 input 数据
});

// 创建 output_node
tf::Task outputTask = taskflow.emplace([ctx]() {
    auto result = ctx->getString("encoder_output");
    // 写入输出文件或回显
});

// 连接到图
for (auto& [name, task] : tasks) {
    // 找到所有无前置的节点（源节点）
    // inputTask.precede(sourceNodes)
}

// 找到所有无后继的节点（汇节点）
// sinkNodes.precede(outputTask)
```

当前实现简化此步骤——外部直接设置 `Context` 的初始数据，执行完成后直接读取结果。input/output 节点为后续扩展保留。

---

## 4. Context 传递

### 4.1 共享指针模型

所有 Taskflow 节点共享同一个 `Context` 实例，使用 `std::shared_ptr<Context>` 管理生命周期：

```cpp
auto sharedCtx = std::make_shared<Context>();
sharedCtx->set("input", rawData);
```

> `Context` 定义见 `MODULE-DESIGN.md §2.1`

### 4.2 Lambda 捕获

每个 task 的 lambda 通过值捕获 `shared_ptr`，确保整个执行期间 Context 存活：

```cpp
for (auto& filterDef : filters) {
    tasks[filterDef.name] = taskflow.emplace(
        [p = proxy.get(), ctx = sharedCtx]() {
            p->process(*ctx);
        }
    );
}
```

### 4.3 线程安全性

```mermaid
flowchart LR
    subgraph "DAG 执行"
        A["节点 A<br/>写 key_x"] --> B["节点 B<br/>读 key_x"]
        A --> C["节点 C<br/>写 key_y"]
    end

    subgraph "安全分析"
        S1["同一 key 的读写<br/>有前后依赖 → 天然串行"]
        S2["不同 key 的写<br/>无依赖 → 并行安全"]
        S3["多个节点读同一 key<br/>只读无竞争"]
    end
```

- Taskflow 的并行 node 通过 `precede()` 保证依赖关系
- **同一 key** 的写→读链由 DAG 边保证顺序
- **不同 key** 的并行写入不会冲突（`std::map` 不同 entry）
- 因此 `Context` **不需要额外加锁**

---

## 5. 执行模型

### 5.1 Executor 工作线程池

```cpp
// PipelineContext 中
tf::Executor executor(config_.numThreads);
```

- `numThreads` 默认值 = 4（可配置）
- 每个工作线程从就绪队列中取出可执行的任务
- 工作线程数量应 ≥ 图中最大并行分支数

### 5.2 并行度与物理并行

```mermaid
gantt
    title 执行并行度
    dateFormat  YYYY-MM-DD
    axisFormat  %b %d

    section decoder
    decoder           :a, 2024-01-01, 1d
    section normalize
    normalize         :b, after a, 1d
    section analyze
    analyze           :c, after a, 1.6d
    section encoder
    encoder           :d, after c, 1d
```

- **逻辑并行**：Taskflow 识别无依赖关系的节点（如 normalize 和 analyze）
- **物理并行**：每个逻辑并行节点对应一个**独立子进程**，在 OS 层面真实并行
- **线程→进程映射**：Executor 工作线程调用 `ShmProxy::process()`，该方法通过 UDS 与子进程同步通信，阻塞等待期间线程可调度其他就绪任务

> 进程模型和 IPC 详见 `PLUGIN-SYSTEM-DESIGN.md §2.1` 和 `§6`

### 5.3 执行生命周期

```cpp
// PipelineContext::run()
Context PipelineContext::run(Context input) {
    buildGraph();                              // 构建/重建图
    auto ctx = std::make_shared<Context>(std::move(input));
    executor_.run(taskflow_).wait();           // 等待整个 DAG 完成
    return *ctx;
}
```

```mermaid
sequenceDiagram
    participant Caller as 调用方
    participant PC as PipelineContext
    participant EX as Executor
    participant N1 as node(decoder)
    participant N2 as node(normalize)
    participant N3 as node(analyze)

    Caller->>PC: run(input)
    PC->>PC: buildGraph()
    PC->>EX: executor.run(taskflow)
    EX->>N1: 调度 decoder
    Note over N1: ShmProxy::process()
    N1-->>EX: 完成
    EX->>N2: 调度 normalize (就绪)
    EX->>N3: 调度 analyze (就绪, 并行)
    Note over N2,N3: 物理并行
    N2-->>EX: 完成
    N3-->>EX: 完成
    EX-->>PC: wait() 返回
    PC-->>Caller: return ctx
```

---

## 6. 错误传播

### 6.1 节点级错误

ShmProxy::process() 遇到错误时的行为：

```cpp
// ShmProxy::process() 错误处理
void ShmProxy::process(Context& ctx) {
    if (!mgr_.isRunning(filterName_)) {
        ctx.setError(filterName_, "process not running");
        return;  // 不抛异常，仅记录错误
    }

    // ... 正常流程 ...

    if (ms.tryReceive(reply, config_.timeout.count())) {
        if (reply.type == MessageType::ERROR) {
            ctx.setError(filterName_, reply.payload);
            // 不抛异常，让 DAG 继续执行
        }
    } else {
        ctx.setError(filterName_, "timeout");
    }
}
```

> 详见 `MODULE-DESIGN.md §3.2`

### 6.2 DAG 级策略

| 策略 | 行为 | 适用场景 |
|------|------|---------|
| **记录并继续**（当前实现） | 节点设置 error，不抛异常，DAG 继续执行后续节点 | 非关键 filter 可跳过 |
| **快速失败** | 节点抛异常 → Taskflow 取消所有未执行节点 | 关键 filter 失败时必须终止 |
| **条件路径** | 根据 error 状态决定是否执行下游节点 | 高级场景，需自定义 task |

当前采用**记录并继续**策略：每个 ShmProxy 在处理失败时通过 `ctx.setError()` 记录错误，但不抛异常。下游节点自行判断是否可执行。

### 6.3 节点跳过模式

下游节点可检查上游是否出错：

```cpp
// ShmProxy（增强版）
void ShmProxy::process(Context& ctx) {
    // 检查上游是否有未处理错误
    if (shouldSkip(ctx)) {
        return;  // 跳过本节点
    }
    // ... 正常处理 ...
}

bool ShmProxy::shouldSkip(Context& ctx) {
    for (auto& upstream : upstreamFilters_) {
        if (ctx.hasError(upstream)) return true;
    }
    return false;
}
```

---

## 7. 动态图重建

### 7.1 配置变更流程

当 pipeline 配置发生变化时，PipelineContext 支持重建整个 DAG：

```mermaid
sequenceDiagram
    participant Caller as 调用方
    participant PC as PipelineContext
    participant PM as PluginProcessManager
    participant GB as GraphBuilder

    Caller->>PC: rebuild(config)
    PC->>PC: executor.wait_for_all()
    PC->>PM: shutdownAll()
    Note over PM: 终止所有子进程
    PC->>PM: startAll(newFilters)
    Note over PM: 启动新子进程
    PC->>GB: build(taskflow, newFilters, edges)
    Note over GB: 构建新 DAG
    PC-->>Caller: 就绪
```

```cpp
void PipelineContext::rebuildGraph() {
    executor_.wait_for_all();          // 1. 等待当前执行完成
    taskflow_.clear();                 // 2. 清空旧图
    buildGraph();                      // 3. 重建
}
```

> 参考 `MODULE-DESIGN.md §6.3`

### 7.2 热插拔场景

热插拔单个 filter（替换子进程而不中断整条管道）是后续扩展方向，当前版本需要完整重建：

- 调用 `rebuildGraph()` 前需确保当前 `run()` 已完成
- `rebuildGraph()` 不会自动重启子进程——由调用方先调用 `shutdownAll()` / `startAll()`

---

## 8. 设计权衡与限制

| 决策 | 原因 | 影响 |
|------|------|------|
| 共享 `shared_ptr<Context>` | 避免节点间数据拷贝 | 需要确保写不同 key 的节点无依赖时不会竞争 |
| `process()` 不抛异常 | 错误由 Context 携带，DAG 可继续执行 | 下游节点需主动检查上游错误 |
| 节点仅存轻量 lambda | Taskflow 节点不可拷贝，值捕获 proxy 指针 | 需确保 ShmProxy 生命周期 ≥ taskflow |
| 构建时环检测 | Taskflow 运行期环会导致死锁 | 增加构建期开销（`O(V+E)`） |

---

## 9. 相关文档

| 文档 | 引用内容 |
|------|---------|
| `PLUGIN-SYSTEM-DESIGN.md §2` | 进程模型和系统架构 |
| `PLUGIN-SYSTEM-DESIGN.md §6` | IPC 双通道设计（SHM + UDS） |
| `PLUGIN-SYSTEM-DESIGN.md §8` | Taskflow 集成概览和物理并行示例 |
| `MODULE-DESIGN.md §2.1` | Context 数据上下文 |
| `MODULE-DESIGN.md §3.1` | PluginProcessManager 子进程管理 |
| `MODULE-DESIGN.md §3.2` | ShmProxy Taskflow 节点代理 |
| `MODULE-DESIGN.md §3.3` | PipelineContext 编排入口 |
| `MODULE-DESIGN.md §6` | Taskflow 集成层（GraphBuilder 类定义） |
| `MODULE-DESIGN.md §9` | 错误码定义 |
