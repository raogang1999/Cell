/// @file state_machine.cpp
/// @brief Unit 5 实验: 状态机模拟（不需要 root）
///
/// 展示有限状态机 + 非法转换检测

#include <cstdio>
#include <stdexcept>
#include <string>

enum class State { Created, Running, Frozen, Exited, Destroyed };

const char* state_name(State s) {
    switch (s) {
    case State::Created:   return "Created";
    case State::Running:   return "Running";
    case State::Frozen:    return "Frozen";
    case State::Exited:    return "Exited";
    case State::Destroyed: return "Destroyed";
    }
    return "?";
}

class CellSim {
  public:
    explicit CellSim(const std::string& id) : id_(id) {
        printf("[%s] 创建，状态: %s\n", id_.c_str(), state_name(state_));
    }

    void transition(State to) {
        if (!is_valid(state_, to)) {
            printf("[%s] ✗ 非法转换: %s → %s\n", id_.c_str(),
                   state_name(state_), state_name(to));
            throw std::runtime_error("invalid transition");
        }
        printf("[%s] ✓ %s → %s\n", id_.c_str(),
               state_name(state_), state_name(to));
        state_ = to;
    }

    State state() const { return state_; }

  private:
    std::string id_;
    State state_ = State::Created;

    static bool is_valid(State from, State to) {
        switch (from) {
        case State::Created:
            return to == State::Running || to == State::Destroyed;
        case State::Running:
            return to == State::Frozen || to == State::Exited ||
                   to == State::Destroyed;
        case State::Frozen:
            return to == State::Running || to == State::Exited ||
                   to == State::Destroyed;
        case State::Exited:
            return to == State::Destroyed;
        case State::Destroyed:
            return false;
        }
        return false;
    }
};

int main() {
    printf("=== Cell 状态机模拟 ===\n\n");

    // 正常生命周期
    printf("--- 正常流程 ---\n");
    CellSim cell1("cell-01");
    cell1.transition(State::Running);
    cell1.transition(State::Frozen);
    cell1.transition(State::Running);
    cell1.transition(State::Exited);
    cell1.transition(State::Destroyed);

    // 非法转换
    printf("\n--- 非法转换检测 ---\n");
    CellSim cell2("cell-02");
    try {
        cell2.transition(State::Frozen); // Created → Frozen 非法!
    } catch (const std::runtime_error&) {
        printf("    → 异常捕获成功\n");
    }

    CellSim cell3("cell-03");
    cell3.transition(State::Running);
    cell3.transition(State::Exited);
    try {
        cell3.transition(State::Running); // Exited → Running 非法!
    } catch (const std::runtime_error&) {
        printf("    → 异常捕获成功\n");
    }

    printf("\n合法转换表:\n");
    printf("  Created  → Running, Destroyed\n");
    printf("  Running  → Frozen, Exited, Destroyed\n");
    printf("  Frozen   → Running, Exited, Destroyed\n");
    printf("  Exited   → Destroyed\n");
    printf("  Destroyed → (无)\n");

    return 0;
}
