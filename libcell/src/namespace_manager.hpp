/// @file namespace_manager.hpp
/// @brief 进程隔离 — clone() 创建隔离子进程
#pragma once

#include <cell/config.hpp>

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

    /// 写入 uid_map / gid_map（User Namespace）
    /// 必须在 clone 后、子进程 exec 前由父进程调用
    static void write_id_maps(pid_t child_pid,
                              const IdMap& uid_map,
                              const IdMap& gid_map);

    /// 检测当前环境是否支持 User Namespace
    static bool detect_userns_support();

  private:
    static constexpr size_t STACK_SIZE = 1024 * 1024; // 1MB 子进程栈
};

} // namespace cell::detail
