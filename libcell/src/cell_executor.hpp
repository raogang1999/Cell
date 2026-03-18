/// @file cell_executor.hpp
/// @brief 执行引擎 — Template Method 编排各隔离步骤
#pragma once

#include <cell/config.hpp>
#include <cell/result.hpp>

#include <chrono>
#include <string>
#include <vector>

namespace cell::detail {

class CellExecutor {
  public:
    /// 执行命令的完整流程（同步返回）
    static ExecResult run(const std::string& cell_id,
                          const CellConfig& config,
                          const std::string& rootfs_path,
                          const std::string& command,
                          const std::vector<std::string>& args,
                          std::chrono::milliseconds timeout);

  private:
    /// 子进程入口
    static int child_entry(const std::string& cell_id,
                           const CellConfig& config,
                           const std::string& rootfs_path,
                           const std::string& command,
                           const std::vector<std::string>& args,
                           int stdout_fd, int stderr_fd);

    /// 等待子进程完成或超时
    static ExecResult wait_for_child(pid_t child_pid,
                                     std::chrono::milliseconds timeout,
                                     int stdout_read_fd, int stderr_read_fd);

    /// 从 fd 读取全部数据
    static std::string read_all(int fd);
};

} // namespace cell::detail
