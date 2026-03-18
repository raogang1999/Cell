# Cell — 轻量级 Linux 容器库

> 通用的 OS 级进程隔离库。提供 Linux 容器原语的 C++20 封装。

## 项目状态

🚧 **开发中** — Phase 0 (项目初始化)

## 快速开始

```bash
# 构建
mkdir build && cd build
cmake ..
make -j$(nproc)

# 运行测试（部分测试需要 sudo）
ctest                    # 用户态测试
sudo ctest               # 全部测试
```

## 文档

- [设计文档](doc/09-ContainerLib设计文档.md) — 架构设计与详细接口
- [项目工作流 (SOP)](doc/00-SOP-项目实施工作流.md) — 开发流程与规范
- [教程](doc/tutorials/) — 从零开始的系统学习路径

## 教程目录

| Unit | 主题 | 对应 Phase |
|------|------|-----------|
| Unit 0 | Linux 基础：进程与虚拟文件系统 | Phase 0 |
| Unit 1 | 进程隔离：clone() 与 Namespace | Phase 1 |
| Unit 2 | 文件系统隔离：bind mount 与 pivot_root | Phase 1 |
| Unit 3 | 资源限制：cgroup 与 RAII | Phase 2 |
| Unit 4 | 安全过滤：seccomp-BPF | Phase 3 |
| Unit 5 | 网络隔离：veth 与 bridge | Phase 3 |
| Unit 6 | 性能与工程：池化、OverlayFS、可观测 | Phase 4 |

## 系统要求

- Linux 5.x+ (WSL2 兼容)
- g++ 11+ 或 clang++ 14+ (C++20)
- CMake 3.20+
- root 或对应 capability（运行容器时）

## 许可

MIT
