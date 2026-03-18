/// @file isolation_strategy.hpp
/// @brief 三级隔离策略 — Strategy 模式
#pragma once

#include <cell/config.hpp>

#include <memory>
#include <string>
#include <sys/types.h>

namespace cell::detail {

/// 隔离策略抽象基类
class IsolationStrategy {
  public:
    virtual ~IsolationStrategy() = default;

    /// clone 系统调用的 flags
    virtual int clone_flags() const = 0;

    /// 子进程内执行的隔离设置（在 execvp 之前）
    virtual void setup_child(const std::string& cell_id,
                             const CellConfig& config,
                             const std::string& rootfs_path) = 0;

    /// 父进程在 clone 后执行的设置
    virtual void setup_parent(const std::string& cell_id,
                              pid_t child_pid,
                              const CellConfig& config) = 0;

    /// 子进程退出后的清理
    virtual void cleanup(const std::string& cell_id) = 0;
};

/// None: 不隔离，直接 fork+exec
class NoneStrategy : public IsolationStrategy {
  public:
    int clone_flags() const override;
    void setup_child(const std::string& cell_id,
                     const CellConfig& config,
                     const std::string& rootfs_path) override;
    void setup_parent(const std::string& cell_id,
                      pid_t child_pid,
                      const CellConfig& config) override;
    void cleanup(const std::string& cell_id) override;
};

/// Partial: PID + UTS + Mount NS + Cgroup，不含 seccomp 和网络
class PartialStrategy : public IsolationStrategy {
  public:
    int clone_flags() const override;
    void setup_child(const std::string& cell_id,
                     const CellConfig& config,
                     const std::string& rootfs_path) override;
    void setup_parent(const std::string& cell_id,
                      pid_t child_pid,
                      const CellConfig& config) override;
    void cleanup(const std::string& cell_id) override;
};

/// Full: 全部 NS + Cgroup + Seccomp + Network
class FullStrategy : public IsolationStrategy {
  public:
    int clone_flags() const override;
    void setup_child(const std::string& cell_id,
                     const CellConfig& config,
                     const std::string& rootfs_path) override;
    void setup_parent(const std::string& cell_id,
                      pid_t child_pid,
                      const CellConfig& config) override;
    void cleanup(const std::string& cell_id) override;
};

/// 工厂方法：根据 IsolationLevel 创建策略
std::unique_ptr<IsolationStrategy> make_strategy(IsolationLevel level);

} // namespace cell::detail
