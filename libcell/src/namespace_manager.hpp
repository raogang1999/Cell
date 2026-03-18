/// @file namespace_manager.hpp
/// @brief 进程隔离 — clone() 创建隔离子进程
#pragma once

#include <functional>
#include <string>
#include <sys/types.h>

namespace cell::detail {

class NamespaceManager {
  public:
    /// 创建隔离子进程
    /// @param child_func  子进程入口函数，返回 exit code
    /// @param clone_flags clone() 标志位（由 IsolationStrategy 提供）
    /// @returns 子进程 PID（宿主机侧）
    static pid_t create_isolated_process(std::function<int()> child_func,
                                         int clone_flags);

    /// 设置容器 hostname
    static void set_hostname(const std::string& name);

    /// 重新挂载 /proc（PID namespace 需要）
    static void remount_proc();

  private:
    static constexpr size_t STACK_SIZE = 1024 * 1024; // 1MB 子进程栈
};

} // namespace cell::detail
