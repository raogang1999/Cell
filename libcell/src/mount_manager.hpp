/// @file mount_manager.hpp
/// @brief 文件系统隔离 — bind mount + pivot_root + OverlayFS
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
                             const std::string& working_dir,
                             bool rootless = false);

    /// 只做 bind mount（无 pivot_root，用于 Partial 模式）
    /// 在子进程内调用
    static void setup_bind_mounts(const std::vector<MountEntry>& mounts);

    /// 路径清理：防止路径穿越攻击
    static std::string sanitize_path(const std::string& path);

    /// 设置 OverlayFS rootfs
    /// @param lower_dir  只读基础层
    /// @param upper_dir  可写层（每容器独立）
    /// @param work_dir   OverlayFS 工作目录
    /// @param merged_dir 合并后的挂载点
    static void setup_overlay(const std::string& lower_dir,
                              const std::string& upper_dir,
                              const std::string& work_dir,
                              const std::string& merged_dir);

    /// 清理 OverlayFS（unmount + 删除 upper/work）
    static void cleanup_overlay(const std::string& merged_dir,
                                const std::string& upper_dir,
                                const std::string& work_dir);

  private:
    /// pivot_root 切换根文件系统
    static void do_pivot_root(const std::string& new_root,
                              bool rootless = false);

    /// 挂载虚拟文件系统 (proc, tmp, dev)
    /// @param rootless  如果为 true，使用 bind mount 替代 mknod 创建设备节点
    static void mount_virtual_filesystems(bool rootless = false);
};

} // namespace cell::detail
