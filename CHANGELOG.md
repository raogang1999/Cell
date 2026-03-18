# Changelog

## [v0.3] — Phase 4: 性能与可观测

### 新增
- **CellPool** 对象池：预分配容器 ID，`acquire()` / `release()` 接口
- **ResourceUsage** 统计修复：
  - `peak_memory_bytes` 读取 cgroup `memory.peak`（v2）/ `memory.max_usage_in_bytes`（v1）
  - `cpu_time_us` 读取 cgroup `cpu.stat` → `usage_usec`（v2）/ `cpuacct.usage`（v1）
- **OverlayFS** 集成：`setup_overlay()` / `cleanup_overlay()`，通过 `CellConfig::use_overlay()` 开启
- **孤儿清理**：`CellManager` 构造时扫描残留 cgroup 目录，杀死孤儿进程并删除目录
- Unit 6 教程：性能与工程
- README 更新：Quick Start 代码示例 + API 概览

### 修复
- `peak_memory_bytes` 从读 `memory.current` 改为读 `memory.peak`
- `cpu_time_us` 从未填充改为从 cgroup cpu.stat 读取

---

## [v0.2] — Phase 3: 安全与网络隔离

### 新增
- **Seccomp-BPF** 系统调用过滤：Permissive（黑名单）+ Strict（白名单）
- **IsolationStrategy** 策略模式：None / Partial / Full 三级隔离
- **NetworkManager** 网络隔离：veth + bridge + NAT
- 状态机完善：11 个状态转换测试
- Unit 4-5 教程 + 3 个学习示例

---

## [v0.1] — Phase 2: 资源限制

### 新增
- **cgroup v2/v1** 双后端（Strategy 模式）
- 内存、CPU、进程数限制
- OOM 检测（memory.events 解析）
- **CgroupGuard** / **FdGuard** RAII 守卫
- 同步管道解决 clone 竞态条件
- Unit 3 教程 + 3 个学习示例

---

## [v0.1-alpha] — Phase 1: 核心隔离

### 新增
- **NamespaceManager**：clone() 封装 + PID/UTS/Mount NS
- **MountManager**：bind mount + pivot_root + 路径清理
- **CellState** 状态机：Created → Running → Frozen → Exited → Destroyed
- **CellExecutor**：进程执行引擎（stdout/stderr 捕获、超时、信号处理）
- **CellManager** Facade：公共 API（Pimpl 模式）
- Unit 1-2 教程 + 7 个学习示例
