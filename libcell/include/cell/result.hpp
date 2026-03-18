/// @file cell/result.hpp
/// @brief ExecResult + ExitReason + ResourceUsage
#pragma once

#include <cstdint>
#include <string>

namespace cell {

/// 退出原因
enum class ExitReason {
    Normal,        // 正常退出
    OOMKilled,     // 内存超限被 cgroup 杀死
    TimeoutKilled, // 超时被 SIGKILL
    Cancelled,     // 被外部调用 destroy() 取消
    SeccompKilled, // 触发 seccomp 过滤器
    SignalKilled,  // 被其他信号杀死
    ExecFailed     // execvp 失败（命令不存在等）
};

/// 资源使用统计
struct ResourceUsage {
    uint64_t peak_memory_bytes = 0; // 内存峰值
    uint64_t cpu_time_us = 0;       // CPU 时间（微秒）
    uint64_t wall_time_us = 0;      // 墙钟时间（微秒）
};

/// 执行结果
struct ExecResult {
    int exit_code = -1;
    ExitReason reason = ExitReason::Normal;
    std::string stdout_data;
    std::string stderr_data;
    ResourceUsage usage;

    bool success() const {
        return exit_code == 0 && reason == ExitReason::Normal;
    }
    bool oom() const { return reason == ExitReason::OOMKilled; }
    bool timeout() const { return reason == ExitReason::TimeoutKilled; }
};

} // namespace cell
