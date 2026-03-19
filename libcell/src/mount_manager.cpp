#include "mount_manager.hpp"
#include "log.hpp"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cell/errors.hpp>

namespace fs = std::filesystem;

namespace cell::detail {

std::string MountManager::sanitize_path(const std::string& path) {
    auto canonical = fs::weakly_canonical(path);

    static const std::vector<std::string> forbidden_prefixes = {
        "/proc", "/sys/fs/cgroup", "/sys/kernel"};

    for (const auto& prefix : forbidden_prefixes) {
        if (canonical.string().starts_with(prefix)) {
            throw CellConfigError("mount path '" + path + "' is forbidden");
        }
    }

    return canonical.string();
}

void MountManager::setup_bind_mounts(const std::vector<MountEntry>& mounts) {
    for (const auto& entry : mounts) {
        std::string host = sanitize_path(entry.host_path);
        const std::string& container = entry.container_path;

        // 确保容器内目标目录存在
        std::error_code ec;
        fs::create_directories(container, ec);

        CELL_LOG_DEBUG("bind mount: %s -> %s (ro=%d)", host.c_str(),
                       container.c_str(), entry.readonly);

        if (mount(host.c_str(), container.c_str(), nullptr, MS_BIND | MS_REC,
                  nullptr) < 0) {
            CELL_LOG_ERROR("bind mount %s -> %s failed: %s", host.c_str(),
                           container.c_str(), strerror(errno));
            throw CellCreateError(
                "", "bind mount failed: " + std::string(strerror(errno)));
        }

        // 如果只读，remount 为 readonly
        if (entry.readonly) {
            if (mount(nullptr, container.c_str(), nullptr,
                      MS_BIND | MS_REC | MS_REMOUNT | MS_RDONLY,
                      nullptr) < 0) {
                CELL_LOG_WARN("remount readonly %s failed: %s",
                              container.c_str(), strerror(errno));
            }
        }
    }
}

void MountManager::mount_virtual_filesystems(bool rootless) {
    // /proc — 由 NamespaceManager::remount_proc() 处理

    // /tmp — tmpfs
    mkdir("/tmp", 0755);
    if (mount("tmpfs", "/tmp", "tmpfs", 0, "size=64m") < 0) {
        CELL_LOG_WARN("mount /tmp tmpfs failed: %s", strerror(errno));
    }

    // /dev — 最小 dev（只需几个基本设备）
    mkdir("/dev", 0755);
    if (mount("tmpfs", "/dev", "tmpfs", MS_NOSUID | MS_STRICTATIME, "mode=755,size=1m") < 0) {
        CELL_LOG_WARN("mount /dev tmpfs failed: %s", strerror(errno));
    } else {
        if (rootless) {
            // Rootless: mknod 不可用，用 bind mount 从宿主绑定设备节点
            static const char* dev_nodes[] = {
                "/dev/null", "/dev/zero", "/dev/random", "/dev/urandom"
            };
            for (const char* dev : dev_nodes) {
                // 在新 tmpfs 上创建空文件作为挂载点
                int fd = open(dev, O_RDONLY | O_CREAT, 0666);
                if (fd >= 0) close(fd);
                if (mount(dev, dev, nullptr, MS_BIND, nullptr) < 0) {
                    CELL_LOG_WARN("bind mount %s failed: %s", dev,
                                 strerror(errno));
                } else {
                    CELL_LOG_DEBUG("bind mount %s (rootless)", dev);
                }
            }
        } else {
            // Root: 直接 mknod 创建设备节点
            mknod("/dev/null", S_IFCHR | 0666, makedev(1, 3));
            mknod("/dev/zero", S_IFCHR | 0666, makedev(1, 5));
            mknod("/dev/random", S_IFCHR | 0666, makedev(1, 8));
            mknod("/dev/urandom", S_IFCHR | 0666, makedev(1, 9));
        }
    }
}

void MountManager::do_pivot_root(const std::string& new_root,
                                 bool rootless) {
    // 1. 将 new_root 设为挂载点（pivot_root 要求）
    if (mount(new_root.c_str(), new_root.c_str(), nullptr,
              MS_BIND | MS_REC, nullptr) < 0) {
        throw CellCreateError(
            "", "bind mount rootfs failed: " + std::string(strerror(errno)));
    }

    // 2. 创建旧根挂载点
    std::string old_root = new_root + "/.old_root";
    mkdir(old_root.c_str(), 0700);

    // 3. pivot_root
    if (syscall(SYS_pivot_root, new_root.c_str(), old_root.c_str()) < 0) {
        throw CellCreateError(
            "", "pivot_root failed: " + std::string(strerror(errno)));
    }

    // 4. 切换工作目录
    if (chdir("/") < 0) {
        CELL_LOG_ERROR("chdir(/) failed: %s", strerror(errno));
    }

    // 5. 挂载虚拟文件系统
    mount_virtual_filesystems(rootless);

    // 6. 挂载 /proc
    mkdir("/proc", 0555);
    if (mount("proc", "/proc", "proc", 0, nullptr) < 0) {
        CELL_LOG_WARN("mount /proc failed: %s", strerror(errno));
    }

    // 7. 卸载旧根
    if (umount2("/.old_root", MNT_DETACH) < 0) {
        CELL_LOG_WARN("umount /.old_root failed: %s", strerror(errno));
    }
    rmdir("/.old_root");

    CELL_LOG_DEBUG("pivot_root completed");
}

void MountManager::setup_rootfs(const std::string& rootfs_path,
                                const std::vector<MountEntry>& mounts,
                                const std::string& working_dir,
                                bool rootless) {
    CELL_LOG_INFO("setting up rootfs: %s", rootfs_path.c_str());

    // 先在 rootfs 下创建 bind mount 目标目录
    for (const auto& entry : mounts) {
        std::string target = rootfs_path + entry.container_path;
        std::error_code ec;
        fs::create_directories(target, ec);
    }

    // 在 rootfs 下预先做 bind mount（pivot_root 后路径会变）
    for (const auto& entry : mounts) {
        std::string host = sanitize_path(entry.host_path);
        std::string target = rootfs_path + entry.container_path;

        if (mount(host.c_str(), target.c_str(), nullptr, MS_BIND | MS_REC,
                  nullptr) < 0) {
            throw CellCreateError(
                "", "bind mount " + host + " -> " + target +
                        " failed: " + std::string(strerror(errno)));
        }

        if (entry.readonly) {
            mount(nullptr, target.c_str(), nullptr,
                  MS_BIND | MS_REC | MS_REMOUNT | MS_RDONLY, nullptr);
        }
    }

    // pivot_root
    do_pivot_root(rootfs_path, rootless);

    // 切换到工作目录
    std::error_code ec;
    fs::create_directories(working_dir, ec);
    if (chdir(working_dir.c_str()) < 0) {
        CELL_LOG_WARN("chdir(%s) failed: %s", working_dir.c_str(),
                      strerror(errno));
    }
}

void MountManager::setup_overlay(const std::string& lower_dir,
                                 const std::string& upper_dir,
                                 const std::string& work_dir,
                                 const std::string& merged_dir) {
    CELL_LOG_INFO("setup overlay: lower=%s upper=%s merged=%s",
                  lower_dir.c_str(), upper_dir.c_str(), merged_dir.c_str());

    // 创建所需目录
    std::error_code ec;
    fs::create_directories(upper_dir, ec);
    fs::create_directories(work_dir, ec);
    fs::create_directories(merged_dir, ec);

    // mount -t overlay overlay -o lowerdir=...,upperdir=...,workdir=... merged
    std::string opts = "lowerdir=" + lower_dir +
                       ",upperdir=" + upper_dir +
                       ",workdir=" + work_dir;

    if (mount("overlay", merged_dir.c_str(), "overlay", 0,
              opts.c_str()) < 0) {
        throw CellCreateError(
            "", "overlay mount failed: " + std::string(strerror(errno)));
    }

    CELL_LOG_INFO("overlay mounted at %s", merged_dir.c_str());
}

void MountManager::cleanup_overlay(const std::string& merged_dir,
                                   const std::string& upper_dir,
                                   const std::string& work_dir) {
    // unmount overlay
    if (umount2(merged_dir.c_str(), MNT_DETACH) < 0) {
        CELL_LOG_WARN("overlay umount %s failed: %s", merged_dir.c_str(),
                      strerror(errno));
    }

    // 删除 upper + work（容器可写层数据）
    std::error_code ec;
    fs::remove_all(upper_dir, ec);
    if (ec) {
        CELL_LOG_WARN("remove upper %s failed: %s", upper_dir.c_str(),
                      ec.message().c_str());
    }
    fs::remove_all(work_dir, ec);
    if (ec) {
        CELL_LOG_WARN("remove work %s failed: %s", work_dir.c_str(),
                      ec.message().c_str());
    }

    CELL_LOG_INFO("overlay cleaned up: %s", merged_dir.c_str());
}

} // namespace cell::detail
