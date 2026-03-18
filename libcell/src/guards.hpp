/// @file guards.hpp
/// @brief RAII Guards — CgroupGuard, FileDescriptorGuard
#pragma once

#include "cgroup_manager.hpp"
#include "log.hpp"

#include <string>
#include <unistd.h>

namespace cell::detail {

/// RAII guard：析构时自动清理 cgroup 目录
class CgroupGuard {
  public:
    CgroupGuard(CgroupBackend& backend, std::string cell_id)
        : backend_(backend), cell_id_(std::move(cell_id)) {}

    ~CgroupGuard() {
        if (!released_) {
            try {
                backend_.destroy(cell_id_);
            } catch (...) {
                CELL_LOG_WARN("CgroupGuard cleanup failed for %s",
                              cell_id_.c_str());
            }
        }
    }

    CgroupGuard(const CgroupGuard&) = delete;
    CgroupGuard& operator=(const CgroupGuard&) = delete;

    CgroupGuard(CgroupGuard&& other) noexcept
        : backend_(other.backend_),
          cell_id_(std::move(other.cell_id_)),
          released_(other.released_) {
        other.released_ = true;
    }

    /// 释放所有权（析构时不清理）
    void release() { released_ = true; }

  private:
    CgroupBackend& backend_;
    std::string cell_id_;
    bool released_ = false;
};

/// RAII guard：析构时关闭文件描述符
class FileDescriptorGuard {
  public:
    explicit FileDescriptorGuard(int fd) : fd_(fd) {}

    ~FileDescriptorGuard() {
        if (fd_ >= 0) {
            ::close(fd_);
        }
    }

    FileDescriptorGuard(const FileDescriptorGuard&) = delete;
    FileDescriptorGuard& operator=(const FileDescriptorGuard&) = delete;

    FileDescriptorGuard(FileDescriptorGuard&& other) noexcept
        : fd_(other.fd_) {
        other.fd_ = -1;
    }

    int get() const { return fd_; }

    /// 释放所有权，返回 fd（调用者负责关闭）
    int release() {
        int fd = fd_;
        fd_ = -1;
        return fd;
    }

  private:
    int fd_;
};

} // namespace cell::detail
