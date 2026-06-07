# 文档治理规范 (Documentation Governance)

> 业务无关的通用规范，适用于任何软件项目的文档管理。
> 声明分层原则、目录结构、治理规则，确保文档的完整性、一致性和可维护性。

---

## 1. 分层架构

### 1.1 五层模型总览

文档按照**抽象层次**从高到低分为五层，每层回答一个核心问题，服务不同的受众。

| 层 | 名称 | 核心问题 | 受众 | 内容约束 |
|----|------|---------|------|---------|
| 0 | 导航层 | 文档在哪？ | 所有读者 | 纯索引目录，无技术内容 |
| 1 | 概念层 | 为什么这样设计？ | 架构师、评审者 | 允许架构图和决策表，禁止完整代码块（≤5 行代码引用例外） |
| 2 | 设计层 | 模块做什么？ | 开发者 | 允许类签名、接口定义、伪代码，禁止完整函数体 |
| 3 | 参考层 | 具体怎么做？ | 实现者、运维 | 仅维护路径映射，不内嵌代码副本。解释留给代码本身的注释 |
| 4 | 记录层 | 实际发生了什么？ | 项目经理、审计 | 报告和证据，禁止非事实性描述 |

### 1.2 三维文档空间

文档由三个坐标定位：

```
               抽象层 (Abstraction)
                  ↑
        concept   │  需求决策  架构决策  策略
        design    │  模块设计  数据设计  专题
        refer.    │  路径映射  构建配置  运维手册
                  └─────────────────────────→ 阶段 (Phase)
                     req. → design → impl. → test → deploy
                              │
                              ↓
                        关注点 (Concern)
                    功能 / 数据 / 安全 / 性能
```

- **抽象层**：同一主题在不同抽象层的描述不重复，互相引用
- **阶段**：同一个关注点跨越多个阶段时，信息上浮到概念层或下沉到参考层，不在设计层各阶段间重复
- **关注点**：按领域而非按模块切分，便于跨模块检索

### 1.3 层间引用原则

> 下层引用上层时，不重述上层内容；上层引用下层时，不复制下层细节。

**强制规则：上层文档必须对下层文档强制关联。** 即上层文档在介绍某个主题时，必须：
1. 概要总结该主题在下层文档中的内容（2-5 句）
2. 提供精确的跳转链接到下层文档的具体章节

不得在下层有独立文档的情况下，在上层中完整重述该主题。

**参考层不内嵌代码副本。** 代码的唯一存放位置是项目 `src/`、`include/`、`tests/` 等源码目录。
`3-reference/` 只维护路径映射（见 `3-reference/implementation/README.md`），
通过交叉引用指向实际代码文件。解释性注释应写在代码中，而非在文档里重复。

示例：

- **概念层 → 设计层**：`ShmProxy 是 Taskflow 图中的节点代理，负责与子进程的 SHM+UDS 通信（详见 [MODULE-host.md](../2-design/modules/MODULE-host.md) §3.2）`
- **设计层 → 参考层**：`Context 的序列化/反序列化实现了定长头部 + 变长负载的二进制格式（完整源码见 [Context.cpp](../src/common/Context.cpp)）`
- **概念层 → 参考层**：`构建系统基于 CMake + Conan，具体命令见 [BUILD.md](../3-reference/build/BUILD.md)`

---

## 2. 标准目录结构

```
docs/
├── 0-README.md                    ← 导航：目录 + 阅读路径
│
├── 1-concept/                     ← WHY：决策和理由
│   ├── requirements/
│   │   ├── SRS.md                 │   需求规格说明书
│   │   └── acceptance.md          │   验收标准
│   ├── architecture/
│   │   ├── SYSTEM.md              │   系统架构（模块划分、进程模型、部署拓扑）
│   │   ├── adr/                   │   架构决策记录
│   │   │   ├── 001-title.md       │   每条 ADR 一条文件
│   │   │   └── ...                │   格式见附录 5.1
│   │   └── tech-stack.md          │   技术选型汇总
│   └── strategy/
│       ├── test-strategy.md       │   测试策略（测试分层、工具选型、不替代测试用例）
│       ├── security.md            │   安全策略（威胁模型、防护措施）
│       └── deploy-strategy.md     │   部署策略（蓝绿/灰度、回滚方案）
│
├── 2-design/                      ← WHAT：契约和方案
│   ├── modules/
│   │   ├── MODULE-MAP.md          │   模块依赖图（含模块间接口概述）
│   │   ├── MODULE-core.md         │   核心模块接口（公开类签名，无实现体）
│   │   └── MODULE-plugin.md       │   插件模块接口
│   ├── data/
│   │   ├── DB-SCHEMA.md           │   数据库表结构（字段、类型、索引、外键）
│   │   └── protocol/
│   │       ├── IPC.md             │   进程间消息格式（二进制布局）
│   │       └── REST-API.md        │   HTTP 接口定义（OpenAPI 或等价格式）
│   └── topics/                    │   专题深入（单一横切关注点，算法与权衡）
│       └── *.md                   │   如：一致性方案、调度算法、生命周期
│
├── 3-reference/                   ← HOW：可执行细节
│   ├── implementation/
│   │   ├── src/                   │   按模块组织的完整源码
│   │   └── tests/                 │   测试代码
│   ├── build/
│   │   ├── BUILD.md               │   构建命令和脚本
│   │   └── ci-cd.yml              │   CI 流水线定义
│   └── operations/
│       ├── INSTALL.md             │   部署步骤
│       ├── CONFIG.md              │   配置项说明
│       └── MONITOR.md             │   监控指标和告警
│
├── 4-planning/                    ← WHEN：计划和进度
│   ├── ROADMAP.md                 │   里程碑规划
│   ├── phases/                    │   阶段计划
│   │   ├── PHASE-1-requirements.md
│   │   ├── PHASE-2-design.md
│   │   └── ...
│   └── WBS.md                     │   工作分解结构
│
└── 5-records/                     ← EVIDENCE：执行记录
    ├── decisions.log.md           │   决策日志（ADR 汇总索引，含状态）
    ├── phase-reviews/             │   阶段评审报告
    │   ├── REQ-REVIEW.md          │   需求评审
    │   ├── HLD-REVIEW.md          │   概要设计评审
    │   └── TEST-REPORT.md         │   测试报告
    ├── meetings/                  │   会议纪要
    │   └── YYYY-MM-DD-topic.md
    └── changelog/
        └── CHANGELOG.md           │   变更记录
```

### 2.1 每层目录职责

| 目录 | 应当放入 | 不应当放入 |
|------|---------|-----------|
| `1-concept/requirements/` | 用户视角的需求、验收标准 | 技术方案、模块划分 |
| `1-concept/architecture/` | 架构决策、技术选型理由 | 模块接口签名、数据库字段 |
| `1-concept/strategy/` | 跨阶段策略（测试、安全、部署） | 具体测试用例、配置值 |
| `2-design/modules/` | 模块公开 API 签名、依赖关系 | 函数实现体、`main()`、构建命令 |
| `2-design/data/` | 数据模型、协议定义 | 序列化/反序列化的实现代码 |
| `2-design/topics/` | 单一算法的深入分析和权衡 | 多个无关话题的堆砌 |
| `3-reference/implementation/` | 源码路径映射（遵循 DRY，不内嵌副本） | 设计理由、需求描述 |
| `3-reference/build/` | 构建脚本、CI 配置 | 架构图 |
| `3-reference/operations/` | 部署步骤、配置清单 | 为什么这样部署 |
| `4-planning/` | 里程碑、阶段计划、WBS | 技术方案 |
| `5-records/` | 评审报告、会议纪要、决策日志 | 未发生的事项 |

### 2.2 新增文档归属判断流程

新增文档时，按以下顺序判断归属：

```
1. 这是决策或理由？          → concept/
2. 这是接口或方案约定？       → design/
3. 这是可执行细节或代码？     → reference/
4. 这是计划或跟踪？          → planning/
5. 这是执行产出的证据？       → records/
6. 以上都不对 → 是否需要先在 concept/ 中补充关注点目录？
```

---

## 3. 治理规则

### 3.1 单源真理

每种信息类型有且只有一个存放位置：

| 信息类型 | 唯一位置 |
|---------|---------|
| 需求定义 | `1-concept/requirements/SRS.md` |
| 架构决策及理由 | `1-concept/architecture/adr/` |
| 模块公开 API 签名 | `2-design/modules/MODULE-*.md` |
| 完整函数体 | 项目 [`src/`](../src/)（见 `3-reference/implementation/README.md` 映射） |
| 构建命令 | `3-reference/build/BUILD.md` |
| 测试用例 | 项目 [`tests/`](../tests/)（见 `3-reference/implementation/README.md` 映射） |
| 阶段评审结果 | `5-records/phase-reviews/` |
| 配置项及默认值 | `3-reference/operations/CONFIG.md` |
| 决策状态跟踪 | `5-records/decisions.log.md` |

任何层需要引用上述信息时，**使用交叉引用而非复制内容**。

### 3.2 交叉引用规范

**引用格式：**

```
见 [文档名](相对路径) §章节

示例:
见 [SYSTEM.md](../1-concept/architecture/SYSTEM.md) §2.1 进程模型
详见 [ADR-003](../1-concept/architecture/adr/003-multi-process.md)
类定义见 [MODULE-core.md](../2-design/modules/MODULE-core.md) §3.2
```

**锚定规则：**

| 目标类型 | 锚定方式 | 示例 |
|---------|---------|------|
| 文档章节 | `§X.Y` + 可选章节名 | `§2.1 进程模型` |
| 架构决策 | `ADR-NNN` | `ADR-003` |
| 类/函数 | `@文件名:行号` | `@ShmProxy.h:45` |

**跨层引用示例：**

```markdown
<!-- 在 concept/architecture/SYSTEM.md 中 -->
每个 filter 的接口定义见
[MODULE-plugin.md](../../2-design/modules/MODULE-plugin.md) §5.1，
完整实现见
[DecoderPlugin.cpp](../plugins/decoder/DecoderPlugin.cpp)。
```

### 3.3 抽象层级隔离

各层禁止的内容类型：

| 层 | 禁止 |
|----|-----|
| `concept/` | 完整代码块（超过 5 行的代码引用）、完整的类定义、`.cpp` 实现体、构建命令、测试代码 |
| `design/` | 完整函数体、`main()` 入口、`.cpp` 实现细节、构建脚本、设计理由重述 |
| `reference/` | 设计决策理由、架构图、需求描述、ADR、内嵌源码副本 |
| `planning/` | 技术方案、设计细节、源码 |
| `records/` | 推测性内容、未经评审的结论 |

### 3.4 ADR 纪律

任何非平凡的架构决策必须记录为 ADR（Architecture Decision Record）。

**生命周期：**

```
Proposed → Accepted → Deprecated → Superseded by ADR-NNN
                             ↘ → Archived
```

**ADR 格式：**

```markdown
# ADR-NNN: 标题

## 状态
[Proposed | Accepted | Deprecated | Superseded by ADR-MMM]

## 上下文
触发此决策的背景、约束条件和待解决的问题。

## 决策
最终选择的具体方案。

## 理由
为什么选这个方案：对比了哪些选项、各自的优缺点、选择依据。

## 后果
正面：...
负面：...
（可选）风险缓解措施：...

## 关联
- 见 [SYSTEM.md](../architecture/SYSTEM.md) §X
- 替代方案见 ADR-MMM
```

**纪律：**

- ADR 编号递增，永不复用
- 每个 ADR 一条独立文件存于 `1-concept/architecture/adr/`
- `5-records/decisions.log.md` 维护所有 ADR 的汇总索引和当前状态
- 当决策被替换时，原 ADR 标记 `Superseded by ADR-NNN`，不删除

### 3.5 阶段门禁检查

瀑布流模型下，每个阶段结束时的文档一致性检查清单模板：

```
Phase Gate: [阶段名称] → [下一阶段名称]

□ SRS/需求文档中的每项需求在 MODULE-MAP 中有模块覆盖
□ concept/ 层引用到的 design/ 层文档路径存在
□ design/ 层引用到的 reference/ 层代码路径存在
□ 新增的 ADR 状态为 Accepted 或 Deprecated
□ 无同一信息在多处出现的重复（grep 交叉验证）
□ 所有 cross-ref 链接可解析（路径正确）
□ 本阶段的评审报告已归档到 5-records/phase-reviews/
```

### 3.6 目录变更原则

```
1. 不扩充现有文件 → 确认信息不属于已有目录和文件
2. 先加文件，后加目录 → 单文件不足以撑起新目录
3. 目录名使用单数名词（module 而非 modules，除非概念本身就是复数）
4. 目录层级不超过 3 层（docs/X/Y/Z.md 为上限）
```

---

## 4. 文档生命周期

### 4.1 四阶段模型

```
创建 (Draft)
  │
  ▼
评审 (Review)     ← 同行评审或阶段评审
  │
  ▼
发布 (Published)  ← 评审通过，关联版本号
  │
  ├──→ 废弃 (Deprecated)   ← 被新文档替代或决策变更
  │       │
  │       ▼
  │     归档 (Archived)    ← 保留为审计线索
  │
  └──→ 修订 (Revision)    ← 回到 Draft，内容更新后重新 Review
```

- **Deprecated**：文档头部添加 `> **DEPRECATED**: 见 [新文档](路径)`，内容原文保留
- **Archived**：移入 `5-records/archived/` 或仓库的历史版本
- 禁止物理删除已发布的文档——保留变更轨迹

### 4.2 版本关联

| 发布类型 | 应审查和更新的文档 |
|---------|-----------------|
| 主版本发布 (breaking) | `concept/` 全部、`design/` 全部 |
| 次版本发布 (feature) | `design/` 新增模块、`reference/` 新增代码 |
| 补丁发布 (fix) | `reference/` 相关文件 |
| 任何时候 | ADR 状态随代码变更同步更新 |

### 4.3 废弃流程

1. 在 `5-records/decisions.log.md` 中记录废弃及原因
2. 在废弃文档头部添加标记：
   ```markdown
   > **DEPRECATED**: 本设计已被 [新方案](路径) 替代。
   > 保留本文以供审计参考，新开发请以新方案为准。
   ```
3. 保留原文，不删除

---

## 5. 附录：模板

### 5.1 ADR 模板

`1-concept/architecture/adr/ADR-NNN-title.md`：

```markdown
# ADR-NNN: 标题

## 状态
Proposed

## 上下文
<!-- 触发此决策的背景、约束条件和待解决的问题 -->

## 决策
<!-- 最终选择的具体方案 -->

## 理由
<!-- 为什么选这个方案：对比了哪些选项、各自的优缺点、选择依据 -->

## 后果
正面：
负面：
<!-- 可选：风险缓解措施 -->

## 关联
<!-- 相关文档引用 -->
```

### 5.2 阶段评审检查清单模板

`5-records/phase-reviews/PHASE-N-review.md`：

```markdown
# [阶段名称] 评审报告

日期：YYYY-MM-DD
参与人：

## 检查清单

| 检查项 | 通过 | 备注 |
|-------|------|------|
| 需求全部被覆盖 | □ | |
| 与上一阶段输出一致 | □ | |
| cross-ref 全部可解析 | □ | |
| ADR 状态已更新 | □ | |

## 遗留问题

| 编号 | 问题描述 | 责任人 | 计划关闭日期 |
|-----|---------|-------|------------|
| 1 | | | |

## 结论

[通过 / 有条件通过 / 不通过]
```

### 5.3 交叉引用格式模板

```markdown
<!-- 引用文档章节 -->
见 [文档名](./相对路径) §X.Y

<!-- 引用 ADR -->
详见 ADR-NNN

<!-- 引用代码行 -->
见 @文件名:行号
```
