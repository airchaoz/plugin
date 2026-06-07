# Process Isolation

> 设计层文档。子进程管理、崩溃检测、超时机制的接口定义。完整实现见 [PluginProcessManager.cpp](../../3-reference/implementation/src/host/PluginProcessManager.cpp).

## Isolation Concept

Each filter plugin runs in a dedicated OS process. The host never loads plugin `.so` files — it communicates with child processes exclusively via SHM + UDS. This ensures:

- A crash in any filter process cannot corrupt the host's address space
- A stuck filter only blocks its own Taskflow node (configurable timeout)
- Multiple parallel branches execute in truly separate OS processes

## Crash Sequence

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
```

## Isolation Comparison

| 场景 | 单进程方案 | 多子进程方案 |
|------|-----------|-------------|
| normalize 崩溃 | 所有插件全挂 | 仅 normalize 失败，analyze 不受影响 |
| analyze 死循环 | 阻塞所有后续节点 | 仅 analyze 超时，normalize 正常 |
| 并行分支执行 | 伪并行（单进程排队） | 真实 OS 级并行 |

## PluginProcessManager Interface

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

## ShmProxyConfig

```cpp
struct ShmProxyConfig {
    std::chrono::milliseconds timeout{5000};  // UDS 等待超时
    int max_retries{0};                       // 超时重试次数
};
```

## Timeout Mechanism

- Host 通过 `Poco::Net::Socket::poll(Poco::Timespan)` 实现带超时的 `recv()`
- 超时后 Host 将 Taskflow 节点标记为 ERROR
- 可配置 `max_retries` 自动重试；超过重试次数后该节点标记为永久失败
- 失败节点的下游仍可执行（跳过已失败输入）

## Related

- 概念描述见 [SYSTEM.md](../../1-concept/architecture/SYSTEM.md) §7
- 生命周期管理见 [LIFECYCLE.md](./LIFECYCLE.md)
- 架构决策见 [ADR-002](../../1-concept/architecture/adr/002-multi-process.md)
