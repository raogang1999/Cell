/// @file cell/handle.hpp
/// @brief CellHandle + CellState
#pragma once

#include <cell/config.hpp>
#include <cstdint>
#include <string>
#include <sys/types.h>

namespace cell {

/// 容器运行状态
enum class CellState {
    Created,   // 已创建，尚未执行
    Running,   // 正在执行命令
    Frozen,    // 已冻结
    Exited,    // 已退出
    Destroyed  // 已销毁
};

/// 容器句柄（只读快照）
struct CellHandle {
    std::string id;
    CellState state;
    pid_t pid;               // 宿主机侧 PID（-1 = 未启动）
    IsolationLevel isolation;
    ResourceLimits limits;

    uint64_t current_memory_bytes;
    uint32_t current_pids;
};

} // namespace cell
