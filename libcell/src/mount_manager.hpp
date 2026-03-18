/// @file mount_manager.hpp
/// @brief 文件系统隔离 — bind mount + pivot_root
#pragma once

#include <cell/config.hpp>
#include <string>
#include <vector>

namespace cell::detail {

class MountManager {
  public:
    /// 设置完整的 rootfs 隔离（pivot_root 方式）
    /// 在子进程内调用
    static void setup_rootfs(const std::string& rootfs_path,
                             const std::vector<MountEntry>& mounts,
                             const std::string& working_dir);

    /// 只做 bind mount（无 pivot_root，用于 Partial 模式）
    /// 在子进程内调用
    static void setup_bind_mounts(const std::vector<MountEntry>& mounts);

    /// 路径清理：防止路径穿越攻击
    static std::string sanitize_path(const std::string& path);

  private:
    /// pivot_root 切换根文件系统
    static void do_pivot_root(const std::string& new_root);

    /// 挂载虚拟文件系统 (proc, tmp, dev)
    static void mount_virtual_filesystems();
};

} // namespace cell::detail
