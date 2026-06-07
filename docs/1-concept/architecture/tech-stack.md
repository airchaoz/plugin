# Technology Stack

| 组件 | 选型 | 版本 | 用途 |
|------|------|------|------|
| 构建系统 | CMake | ≥3.22 | 跨平台构建编排 |
| 包管理 | Conan | — | 第三方依赖管理 |
| 语言标准 | C++ | 17 | 基础开发语言 |
| 系统框架 | POCO | 1.13.3 | IPC、进程管理、动态加载 |
| DAG 引擎 | Taskflow | 3.7.0 | 管道编排与并行调度 |

## 选型理由

- **POCO**：提供 SharedMemory、Process、LocalSocket、ClassLoader 等组件，覆盖 IPC、进程管理、动态库加载所有需求，减少自定义基础设施代码。
- **Taskflow**：轻量级 C++ DAG 构建和线程池执行引擎，Task 节点可映射到子进程 IPC 操作，适合描述 filter 管道的并行依赖关系。
- **CMake + Conan**：行业标准 C++ 构建栈，Conan 管理 POCO 和 Taskflow 的二进制依赖，CMake 提供跨平台构建。

## 相关文档

- 见 [SYSTEM.md](./SYSTEM.md) §10
- 决策记录见 [ADR-001](./adr/001-tech-stack.md)
