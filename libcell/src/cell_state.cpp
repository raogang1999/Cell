#include "cell_state.hpp"
#include "log.hpp"

#include <cell/errors.hpp>

namespace cell::detail {

Cell::Cell(std::string id, CellConfig config)
    : id_(std::move(id)), config_(std::move(config)) {}

bool Cell::is_valid_transition(CellState from, CellState to) const {
    switch (from) {
    case CellState::Created:
        return to == CellState::Running || to == CellState::Destroyed;
    case CellState::Running:
        return to == CellState::Frozen || to == CellState::Exited ||
               to == CellState::Destroyed;
    case CellState::Frozen:
        return to == CellState::Running || to == CellState::Exited ||
               to == CellState::Destroyed;
    case CellState::Exited:
        return to == CellState::Destroyed;
    case CellState::Destroyed:
        return false;
    }
    return false;
}

static const char* state_name(CellState s) {
    switch (s) {
    case CellState::Created:   return "Created";
    case CellState::Running:   return "Running";
    case CellState::Frozen:    return "Frozen";
    case CellState::Exited:    return "Exited";
    case CellState::Destroyed: return "Destroyed";
    }
    return "Unknown";
}

void Cell::transition_to(CellState new_state) {
    if (!is_valid_transition(state_, new_state)) {
        throw CellStateError(id_, state_name(state_), state_name(new_state));
    }
    CELL_LOG_DEBUG("cell %s: %s -> %s", id_.c_str(), state_name(state_),
                   state_name(new_state));
    state_ = new_state;
}

CellHandle Cell::to_handle() const {
    return CellHandle{
        .id = id_,
        .state = state_,
        .pid = pid_,
        .isolation = config_.get_isolation(),
        .limits = config_.get_resources(),
        .current_memory_bytes = 0, // Phase 2 填充
        .current_pids = 0,         // Phase 2 填充
    };
}

} // namespace cell::detail
