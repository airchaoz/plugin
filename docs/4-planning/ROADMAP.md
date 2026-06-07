# Roadmap — 后续可扩展方向

> Extracted from [PLUGIN-SYSTEM-DESIGN.md](../../2-design/PLUGIN-SYSTEM-DESIGN.md) §13.

---

- **热插拔**：运行时替换单个 filter 的子进程，无需重启整条管道
- **动态图重配置**：根据运行时指标调整 pipeline 拓扑
- **资源限制**：cgroup 限制每个子进程的 CPU/内存
- **监控指标**：Prometheus 导出每个 filter 的处理延迟和吞吐量
