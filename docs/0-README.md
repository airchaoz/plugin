# Documentation Index

> 本文档是项目文档的导航入口。文档治理规范见 `GOVERNANCE.md`。

---

## 阅读路径

| 角色 | 推荐阅读顺序 |
|------|------------|
| 架构师 / 评审者 | `1-concept/architecture/SYSTEM.md` → ADR 决策记录 |
| 开发者 | `2-design/modules/MODULE-MAP.md` → 对应模块设计 → 专题深入 |
| 实现者 / AI Agent | `3-reference/implementation/` → `3-reference/build/BUILD.md` |
| 运维 | `3-reference/operations/` → `3-reference/build/` |

---

## 文档清单

### 第 1 层：概念（WHY）

| 文档 | 说明 |
|------|------|
| `1-concept/architecture/SYSTEM.md` | 系统架构：进程模型、IPC 设计理念、隔离策略 |
| `1-concept/architecture/adr/` | 架构决策记录（ADR），每条文件一条决策 |
| `1-concept/architecture/tech-stack.md` | 技术选型汇总 |

### 第 2 层：设计（WHAT）

| 文档 | 说明 |
|------|------|
| `2-design/modules/MODULE-MAP.md` | 模块划分与依赖关系 |
| `2-design/modules/MODULE-common.md` | Common 模块：Context、ShmChannel、Message 接口 |
| `2-design/modules/MODULE-host.md` | Host 模块：PluginProcessManager、ShmProxy、PipelineContext |
| `2-design/modules/MODULE-runtime.md` | Plugin Runtime 模块：PluginRuntime、PluginLoader |
| `2-design/modules/MODULE-plugin.md` | Plugin 接口模块：FilterPlugin、版本、状态、工厂 |
| `2-design/data/protocol/` | IPC 协议定义（SHM 布局、消息格式） |
| `2-design/topics/CONSTRUCTION.md` | 专题：Taskflow DAG 图构建逻辑 |
| `2-design/topics/LIFECYCLE.md` | 专题：插件生命周期状态机 |
| `2-design/topics/ISOLATION.md` | 专题：进程隔离与异常处理 |

### 第 3 层：参考（HOW）

| 文档 | 说明 |
|------|------|
| `3-reference/implementation/src/` | 完整源码（按模块组织） |
| `3-reference/implementation/tests/` | 测试代码 |
| `3-reference/build/BUILD.md` | 构建命令与 CI 配置 |
| `3-reference/operations/` | 部署与运维手册 |

### 第 4 层：计划（WHEN）

| 文档 | 说明 |
|------|------|
| `4-planning/phases/PHASES.md` | 分阶段实现计划（不含源码） |
| `4-planning/ROADMAP.md` | 未来可扩展方向 |

### 第 5 层：记录（EVIDENCE）

| 文档 | 说明 |
|------|------|
| `5-records/decisions.log.md` | 决策日志（ADR 汇总索引） |
