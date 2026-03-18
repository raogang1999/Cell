/// @file cell/config.hpp
/// @brief CellConfig (Builder) + IsolationLevel + ResourceLimits
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace cell {

/// 隔离等级
enum class IsolationLevel {
    None,    // 不隔离，直接 fork+exec（开发调试用）
    Partial, // PID + Mount + Cgroup，不含 seccomp 和网络隔离
    Full     // 全部隔离：Namespace + Cgroup + Seccomp + Network
};

/// Seccomp 过滤策略
enum class SeccompProfile {
    Disabled,   // 不启用
    Permissive, // 黑名单：禁止已知危险调用
    Strict      // 白名单：只允许安全调用
};

/// 单个 bind mount 配置
struct MountEntry {
    std::string host_path;
    std::string container_path;
    bool readonly = true;
};

/// 资源限制配置
struct ResourceLimits {
    uint64_t memory_bytes = 0;  // 0 = 不限制
    uint32_t cpu_percent = 0;   // 0 = 不限制, 50 = 50%
    uint32_t max_pids = 0;      // 0 = 不限制
    uint64_t max_disk_bytes = 0; // 0 = 不限制
};

/// 容器配置（Builder 模式）
class CellConfig {
  public:
    CellConfig() = default;

    CellConfig& isolation(IsolationLevel level) {
        isolation_ = level;
        return *this;
    }

    CellConfig& memory(uint64_t bytes) {
        resources_.memory_bytes = bytes;
        return *this;
    }

    CellConfig& memory_mb(uint32_t mb) {
        resources_.memory_bytes = static_cast<uint64_t>(mb) * 1024 * 1024;
        return *this;
    }

    CellConfig& cpu(uint32_t percent) {
        resources_.cpu_percent = percent;
        return *this;
    }

    CellConfig& max_pids(uint32_t n) {
        resources_.max_pids = n;
        return *this;
    }

    CellConfig& mount(std::string host, std::string container,
                      bool readonly = true) {
        mounts_.push_back(
            {std::move(host), std::move(container), readonly});
        return *this;
    }

    CellConfig& working_dir(std::string dir) {
        working_dir_ = std::move(dir);
        return *this;
    }

    CellConfig& env(std::string key, std::string value) {
        env_vars_.emplace_back(std::move(key), std::move(value));
        return *this;
    }

    CellConfig& seccomp(SeccompProfile profile) {
        seccomp_ = profile;
        return *this;
    }

    CellConfig& enable_network(bool enable = true) {
        network_ = enable;
        return *this;
    }

    CellConfig& use_overlay(bool enable = true) {
        overlay_ = enable;
        return *this;
    }

    // ---- Getter ----
    IsolationLevel get_isolation() const { return isolation_; }
    const ResourceLimits& get_resources() const { return resources_; }
    const std::vector<MountEntry>& get_mounts() const { return mounts_; }
    const std::string& get_working_dir() const { return working_dir_; }
    const std::vector<std::pair<std::string, std::string>>& get_env() const {
        return env_vars_;
    }
    SeccompProfile get_seccomp() const { return seccomp_; }
    bool get_network() const { return network_; }
    bool get_overlay() const { return overlay_; }

  private:
    IsolationLevel isolation_ = IsolationLevel::Partial;
    ResourceLimits resources_{};
    std::vector<MountEntry> mounts_;
    std::string working_dir_ = "/workspace";
    std::vector<std::pair<std::string, std::string>> env_vars_;
    SeccompProfile seccomp_ = SeccompProfile::Disabled;
    bool network_ = false;
    bool overlay_ = false;
};

} // namespace cell
