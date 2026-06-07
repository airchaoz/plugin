# ADR-002: Multi-Process Architecture

## Status
Accepted

## Context
The plugin system needs to run multiple filter plugins in a DAG pipeline. Requirements include: fault isolation between plugins, true parallel execution, and independent resource management. Two architectures were considered: single subprocess hosting all plugins, and one subprocess per plugin type.

## Decision
One dedicated subprocess per plugin type. Host process owns a `PluginProcessManager` that launches and monitors all child processes. Each child runs a `PluginRuntime` that loads exactly one `.so` and communicates with the host via exclusive SHM + UDS.

## Reason
- **Fault isolation**: A crash in one plugin cannot affect others (separate address spaces)
- **True parallelism**: Multiple Taskflow leaf nodes execute in separate OS processes simultaneously
- **Resource independence**: Each process has its own heap, stack, and file descriptors
- **Simplified per-process setup**: Each child only links its own `.so` and the runtime library

Alternatives considered:
- **Single subprocess + multi-threading**: Threads share address space → one crash takes down all plugins; no OS-level isolation
- **Single subprocess + in-process plugins**: Same isolation issues; memory corruption from one plugin leaks to others
- **Multi-threading with async signals**: Complex signal handling; C++ exceptions in threads are hard to manage safely

## Consequences
Positive:
- Crash of any filter only affects that single filter node
- Normalize and analyze truly run in parallel at the OS level
- Each child process has bounded memory (only one .so loaded)

Negative:
- Higher per-filter overhead (separate process = separate address space, PID, fd table)
- IPC complexity: SHM + UDS dual-channel per filter
- Process lifecycle management (startup coordination, shutdown ordering, zombie reaping)

## Related
- See [SYSTEM.md](../SYSTEM.md) §2.1, §7
- See [ISOLATION.md](../../2-design/topics/ISOLATION.md)
