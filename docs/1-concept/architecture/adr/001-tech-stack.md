# ADR-001: Technology Stack Selection

## Status
Accepted

## Context
Need a C++ framework for IPC (shared memory + Unix domain socket), process management (subprocess launch/monitor/terminate), and dynamic library loading; plus a DAG execution engine for pipeline orchestration. The project targets Linux and requires no platform-specific abstractions.

## Decision
- **POCO** (Foundation, Net, Util) for system-level infrastructure
- **Taskflow** for DAG orchestration and parallel execution
- **CMake ≥3.22** with Conan for build system

## Reason
POCO provides `SharedMemory`, `Process`, `LocalSocket`, and `ClassLoader` out of the box, matching all IPC and plugin-loading requirements without custom OS-level code. Taskflow provides lightweight DAG construction and thread-pool execution, mapping directly to the filter pipeline topology.

Alternatives considered:
- **Boost.Interprocess + Boost.Process + Boost.DLL**: Same capabilities but much heavier dependency chain and slower build times.
- **ZeroMQ / nanomsg**: Overkill for single-host IPC; adds network serialization overhead with no benefit over raw SHM + UDS.
- **TBB flow graph**: Comparable DAG engine but less ergonomic for simple pipeline definitions.

## Consequences
Positive:
- Minimizes custom IPC code — POCO encapsulates POSIX SHM, UDS, and fork semantics
- Battle-tested libraries with active maintenance
- CMake + Conan is the de facto C++ build standard, simplifies onboarding

Negative:
- POCO's static library chain adds ~50 MB to build artifacts
- POCO has a moderate learning curve for developers unfamiliar with it
- Conan adds an extra build step compared to header-only or system-installed dependencies

## Related
- See [SYSTEM.md](../SYSTEM.md) §10
- See [tech-stack.md](../tech-stack.md)
