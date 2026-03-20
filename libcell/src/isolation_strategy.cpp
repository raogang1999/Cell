/// @file isolation_strategy.cpp
/// @brief 三级隔离策略实现
#include "isolation_strategy.hpp"
#include "log.hpp"
#include "mount_manager.hpp"
#include "namespace_manager.hpp"
#include "network_manager.hpp"
#include "seccomp_filter.hpp"

#include <csignal>
#include <cstring>
#include <filesystem>
#include <sched.h>
#include <unistd.h>

namespace cell::detail {

// ============================================================
// NoneStrategy — 不隔离
// ============================================================

int NoneStrategy::clone_flags() const {
    return SIGCHLD;
}

void NoneStrategy::setup_child(const std::string& /*cell_id*/,
                               const CellConfig& /*config*/,
                               const std::string& /*rootfs_path*/) {
    // None 模式不做任何隔离设置
}

void NoneStrategy::setup_parent(const std::string& /*cell_id*/,
                                pid_t /*child_pid*/,
                                const CellConfig& /*config*/) {
    // 无需父进程操作
}

void NoneStrategy::cleanup(const std::string& /*cell_id*/) {
    // 无需清理
}

// ============================================================
// PartialStrategy — PID + UTS + Mount + Cgroup
// ============================================================

int PartialStrategy::clone_flags() const {
    return SIGCHLD | CLONE_NEWPID | CLONE_NEWUTS | CLONE_NEWNS;
}

void PartialStrategy::setup_child(const std::string& cell_id,
                                  const CellConfig& config,
                                  const std::string& rootfs_path) {
    bool rootless = config.get_rootless() == RootlessMode::ForceOn ||
                    (config.get_rootless() == RootlessMode::Auto &&
                     getuid() != 0);

    // 1. hostname
    NamespaceManager::set_hostname("cell-" + cell_id.substr(0, 8));

    // 2. 文件系统
    if (!rootfs_path.empty()) {
        if (config.get_overlay()) {
            // OverlayFS: lower=rootfs_path, upper/work/merged 用临时目录
            std::string base = "/tmp/cell-overlay-" + cell_id;
            MountManager::setup_overlay(
                rootfs_path, base + "/upper", base + "/work", base + "/merged");
            MountManager::setup_rootfs(base + "/merged", config.get_mounts(),
                                       config.get_working_dir(), rootless);
        } else {
            MountManager::setup_rootfs(rootfs_path, config.get_mounts(),
                                       config.get_working_dir(), rootless);
        }
    } else {
        if (!config.get_mounts().empty()) {
            MountManager::setup_bind_mounts(config.get_mounts());
        }
        NamespaceManager::remount_proc();

        // 无 rootfs 时也需要切换工作目录
        auto wd = config.get_working_dir();
        if (!wd.empty() && chdir(wd.c_str()) < 0) {
            CELL_LOG_WARN("chdir(%s) failed: %s", wd.c_str(),
                         strerror(errno));
        }
    }
}

void PartialStrategy::setup_parent(const std::string& /*cell_id*/,
                                   pid_t /*child_pid*/,
                                   const CellConfig& /*config*/) {
    // cgroup 由 executor 统一处理
}

void PartialStrategy::cleanup(const std::string& cell_id) {
    // OverlayFS 清理（如果使用了 overlay）
    std::string base = "/tmp/cell-overlay-" + cell_id;
    std::error_code ec;
    if (std::filesystem::exists(base, ec)) {
        MountManager::cleanup_overlay(base + "/merged", base + "/upper",
                                      base + "/work");
        std::filesystem::remove_all(base, ec);
    }
}

// ============================================================
// FullStrategy — 全部隔离
// ============================================================

int FullStrategy::clone_flags() const {
    return SIGCHLD | CLONE_NEWPID | CLONE_NEWUTS | CLONE_NEWNS |
           CLONE_NEWIPC | CLONE_NEWNET;
}

void FullStrategy::setup_child(const std::string& cell_id,
                               const CellConfig& config,
                               const std::string& rootfs_path) {
    bool rootless = config.get_rootless() == RootlessMode::ForceOn ||
                    (config.get_rootless() == RootlessMode::Auto &&
                     getuid() != 0);

    // 1. hostname
    NamespaceManager::set_hostname("cell-" + cell_id.substr(0, 8));

    // 2. 文件系统
    if (!rootfs_path.empty()) {
        if (config.get_overlay()) {
            std::string base = "/tmp/cell-overlay-" + cell_id;
            MountManager::setup_overlay(
                rootfs_path, base + "/upper", base + "/work", base + "/merged");
            MountManager::setup_rootfs(base + "/merged", config.get_mounts(),
                                       config.get_working_dir(), rootless);
        } else {
            MountManager::setup_rootfs(rootfs_path, config.get_mounts(),
                                       config.get_working_dir(), rootless);
        }
    } else {
        if (!config.get_mounts().empty()) {
            MountManager::setup_bind_mounts(config.get_mounts());
        }
        NamespaceManager::remount_proc();

        // 无 rootfs 时也需要切换工作目录
        auto wd = config.get_working_dir();
        if (!wd.empty() && chdir(wd.c_str()) < 0) {
            CELL_LOG_WARN("chdir(%s) failed: %s", wd.c_str(),
                         strerror(errno));
        }
    }

    // 3. 网络（容器侧）
    if (config.get_network()) {
        NetworkManager::setup_container_side();
    }

    // 4. Seccomp — 必须在 execvp 之前、其他设置之后
    if (config.get_seccomp() != SeccompProfile::Disabled) {
        SeccompFilter::apply(config.get_seccomp());
    }
}

void FullStrategy::setup_parent(const std::string& cell_id,
                                pid_t child_pid,
                                const CellConfig& config) {
    // 网络（宿主侧）
    if (config.get_network()) {
        NetworkManager::setup_host_side(cell_id, child_pid);
    }
}

void FullStrategy::cleanup(const std::string& cell_id) {
    // 网络清理
    NetworkManager::cleanup(cell_id);

    // OverlayFS 清理（如果使用了 overlay）
    std::string base = "/tmp/cell-overlay-" + cell_id;
    std::error_code ec;
    if (std::filesystem::exists(base, ec)) {
        MountManager::cleanup_overlay(base + "/merged", base + "/upper",
                                      base + "/work");
        std::filesystem::remove_all(base, ec);
    }
}

// ============================================================
// 工厂方法
// ============================================================

std::unique_ptr<IsolationStrategy> make_strategy(IsolationLevel level) {
    switch (level) {
    case IsolationLevel::None:
        return std::make_unique<NoneStrategy>();
    case IsolationLevel::Partial:
        return std::make_unique<PartialStrategy>();
    case IsolationLevel::Full:
        return std::make_unique<FullStrategy>();
    }
    return std::make_unique<PartialStrategy>(); // fallback
}

} // namespace cell::detail
