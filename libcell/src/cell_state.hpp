/// @file cell_state.hpp
/// @brief Cell 内部状态管理
#pragma once

#include <cell/config.hpp>
#include <cell/handle.hpp>
#include <string>
#include <sys/types.h>

namespace cell::detail {

class Cell {
  public:
    explicit Cell(std::string id, CellConfig config);

    const std::string& id() const { return id_; }
    CellState state() const { return state_; }
    pid_t pid() const { return pid_; }
    const CellConfig& config() const { return config_; }

    /// 状态转换（内部使用，带校验）
    void transition_to(CellState new_state);

    /// 设置宿主机侧 PID
    void set_pid(pid_t pid) { pid_ = pid; }

    /// 导出只读快照
    CellHandle to_handle() const;

  private:
    std::string id_;
    CellConfig config_;
    CellState state_ = CellState::Created;
    pid_t pid_ = -1;

    bool is_valid_transition(CellState from, CellState to) const;
};

} // namespace cell::detail
