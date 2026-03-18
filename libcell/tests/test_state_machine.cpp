/// @file test_state_machine.cpp
/// @brief Phase 3 测试：Cell 状态机
/// 不需要 root 权限

#include <cell/cell.hpp>
#include <cell/config.hpp>
#include <cell/errors.hpp>
#include <cell/handle.hpp>

#include <cassert>
#include <chrono>
#include <cstdio>
#include <string>

using namespace cell;
using namespace std::chrono_literals;

static int tests_passed = 0;
static int tests_total = 0;

static void check(bool cond, const char* name) {
    tests_total++;
    if (cond) {
        printf("[OK] %s\n", name);
        tests_passed++;
    } else {
        printf("[FAIL] %s\n", name);
    }
}

static void test_list_active() {
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "";
    CellManager mgr(opts);

    auto ids = mgr.list_active();
    check(ids.empty(), "list_active: initially empty");

    auto id1 = mgr.create(CellConfig().isolation(IsolationLevel::None));
    auto id2 = mgr.create(CellConfig().isolation(IsolationLevel::None));

    ids = mgr.list_active();
    check(ids.size() == 2, "list_active: 2 cells");

    mgr.destroy(id1);
    ids = mgr.list_active();
    check(ids.size() == 1, "list_active: 1 after destroy");

    mgr.destroy(id2);
    ids = mgr.list_active();
    check(ids.empty(), "list_active: empty after destroy all");
}

static void test_get_handle() {
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .memory_mb(64);

    auto id = mgr.create(config);
    auto handle = mgr.get_handle(id);

    check(handle.id == id, "handle: id matches");
    check(handle.state == CellState::Created, "handle: state is Created");
    check(handle.isolation == IsolationLevel::Partial,
          "handle: isolation is Partial");
    check(handle.limits.memory_bytes == 64 * 1024 * 1024,
          "handle: memory limit correct");

    mgr.destroy(id);
}

static void test_handle_not_found() {
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "";
    CellManager mgr(opts);

    bool threw = false;
    try {
        mgr.get_handle("nonexistent");
    } catch (const CellNotFoundError&) {
        threw = true;
    }
    check(threw, "handle: not found throws");
}

static void test_invalid_state_transition() {
    // Created → Frozen 是非法的（还没 Running）
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "";
    CellManager mgr(opts);

    auto id = mgr.create(CellConfig().isolation(IsolationLevel::None));

    bool threw = false;
    try {
        mgr.freeze(id);  // Created → Frozen 非法
    } catch (const CellStateError&) {
        threw = true;
    }
    check(threw, "state: Created → Frozen throws CellStateError");

    mgr.destroy(id);
}

static void test_destroy_idempotent() {
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "";
    CellManager mgr(opts);

    auto id = mgr.create(CellConfig().isolation(IsolationLevel::None));
    mgr.destroy(id);
    // 第二次 destroy 应该不抛异常（幂等）
    bool no_throw = true;
    try {
        mgr.destroy(id);
    } catch (...) {
        no_throw = false;
    }
    check(no_throw, "state: destroy is idempotent");
}

int main() {
    printf("=== Phase 3 状态机测试 (不需要 root) ===\n\n");

    test_list_active();
    test_get_handle();
    test_handle_not_found();
    test_invalid_state_transition();
    test_destroy_idempotent();

    printf("\n=== %d/%d 通过 ===\n", tests_passed, tests_total);
    return tests_passed == tests_total ? 0 : 1;
}
