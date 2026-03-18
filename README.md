# Cell — 轻量级 Linux 容器库

> 通用的 OS 级进程隔离库。提供 Linux 容器原语的 C++20 封装。

## 项目状态

✅ **v0.3** — 池化 + 资源监控 + OverlayFS + 崩溃恢复

## 特性

- **三级隔离**：None / Partial / Full（PID + UTS + Mount + IPC + Network）
- **cgroup v2/v1** 资源限制：内存、CPU、进程数
- **Seccomp-BPF** 系统调用过滤：黑名单（Permissive）/ 白名单（Strict）
- **网络隔离**：veth + bridge + NAT
- **OverlayFS** Copy-on-Write 文件系统
- **对象池**（CellPool）：预分配容器 ID，降低创建延迟
- **资源监控**：内存峰值（memory.peak）、CPU 时间、墙钟时间
- **崩溃恢复**：启动时自动清理孤儿 cgroup

## 快速开始

```cpp
#include <cell/cell.hpp>
using namespace cell;

int main() {
    CellManager mgr;

    auto config = CellConfig()
        .isolation(IsolationLevel::Partial)
        .memory_mb(64)
        .max_pids(32);

    auto id = mgr.create(config);
    auto result = mgr.exec(id, "/bin/echo", {"Hello from Cell!"});

    printf("exit=%d  stdout=%s\n", result.exit_code, result.stdout_data.c_str());
    printf("peak_mem=%lu  cpu=%luus  wall=%luus\n",
           result.usage.peak_memory_bytes,
           result.usage.cpu_time_us,
           result.usage.wall_time_us);

    mgr.destroy(id);
}
```

## 构建

```bash
mkdir build && cd build
cmake ..
make -j$(nproc)

# 运行测试（部分测试需要 sudo）
ctest                    # 用户态测试
sudo ctest               # 全部测试
```

## API 概览

| 方法 | 说明 |
|------|------|
| `CellManager(Options)` | 创建管理器（可配置 cgroup_root、pool_size） |
| `create(CellConfig)` | 创建容器，返回 ID |
| `exec(id, cmd, args, timeout)` | 在容器中执行命令（同步） |
| `freeze(id)` / `unfreeze(id)` | 冻结 / 恢复容器 |
| `destroy(id)` | 销毁容器 |
| `get_handle(id)` | 查询容器状态快照 |
| `list_active()` | 列出活跃容器 |

## 文档

- [设计文档](doc/09-ContainerLib设计文档.md) — 架构设计与详细接口
- [项目工作流 (SOP)](doc/00-SOP-项目实施工作流.md) — 开发流程与规范
- [教程](doc/tutorials/) — 从零开始的系统学习路径
- [CHANGELOG](CHANGELOG.md) — 版本变更记录

## 教程目录

| Unit | 主题 | 对应 Phase |
|------|------|-----------|
| Unit 0 | Linux 基础：进程与虚拟文件系统 | Phase 0 |
| Unit 1 | 进程隔离：clone() 与 Namespace | Phase 1 |
| Unit 2 | 文件系统隔离：bind mount 与 pivot_root | Phase 1 |
| Unit 3 | 资源限制：cgroup 与 RAII | Phase 2 |
| Unit 4 | 安全过滤：seccomp-BPF | Phase 3 |
| Unit 5 | 网络隔离与状态机 | Phase 3 |
| Unit 6 | 性能与工程：池化、OverlayFS、可观测 | Phase 4 |

## 系统要求

- Linux 5.x+ (WSL2 兼容)
- g++ 11+ 或 clang++ 14+ (C++20)
- CMake 3.20+
- root 或对应 capability（运行容器时）

## 许可

MIT
