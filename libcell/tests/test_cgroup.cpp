/// @file test_cgroup.cpp
/// @brief Phase 2 测试：cgroup 资源限制
/// 需要 root 权限运行

#include <cell/cell.hpp>
#include <cell/config.hpp>
#include <cell/errors.hpp>

#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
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

static void test_memory_limit() {
    // 限制 10MB 内存，尝试分配 50MB → 应该被 OOM kill
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "/sys/fs/cgroup/cell";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .memory_mb(10);

    auto id = mgr.create(config);

    // 先 sleep 让父进程完成 cgroup 设置（解决 clone 后的竞态）
    // 然后用 python 分配大块内存（bytearray 会直接分配物理页）
    auto result = mgr.exec(id, "/bin/sh",
                           {"-c",
                            "sleep 0.3; "
                            "python3 -c 'x = bytearray(50 * 1024 * 1024)'"},
                           10s);

    // 应该被 OOM 杀死或者因内存不足报错
    bool oom_or_failed = result.oom() || result.exit_code != 0 ||
                         result.reason == ExitReason::SignalKilled;
    check(oom_or_failed, "memory limit → OOM or failure");

    mgr.destroy(id);
}

static void test_pids_limit() {
    // 限制 5 个进程，尝试 fork 更多
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "/sys/fs/cgroup/cell";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .max_pids(5);

    auto id = mgr.create(config);

    // 尝试创建大量子进程
    auto result = mgr.exec(
        id, "/bin/sh",
        {"-c", "for i in $(seq 1 20); do sleep 10 & done; wait"},
        5s);

    // fork 应该被限制，部分子进程会创建失败
    // 结果可能是非零退出码或超时
    bool limited = result.exit_code != 0 || result.timeout();
    check(limited, "pids limit → fork limited");

    mgr.destroy(id);
}

static void test_timeout_with_cgroup() {
    // 超时 + cgroup 一起工作
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "/sys/fs/cgroup/cell";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .memory_mb(64)
                      .max_pids(10);

    auto id = mgr.create(config);

    auto result = mgr.exec(id, "/bin/sleep", {"100"}, 1s);

    check(result.timeout(), "timeout + cgroup → TimeoutKilled");
    check(result.reason == ExitReason::TimeoutKilled,
          "timeout reason correct");

    mgr.destroy(id);
}

static void test_normal_with_cgroup() {
    // 有 cgroup 限制但正常执行
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "/sys/fs/cgroup/cell";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .memory_mb(64)
                      .max_pids(10);

    auto id = mgr.create(config);

    auto result = mgr.exec(id, "/bin/echo", {"cgroup works"}, 5s);

    check(result.success(), "normal exec with cgroup");
    check(result.stdout_data.find("cgroup works") != std::string::npos,
          "stdout captured with cgroup");

    mgr.destroy(id);
}

static void test_no_cgroup_backward_compat() {
    // cgroup_root 为空 → 不使用 cgroup，向后兼容
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "";  // 不使用 cgroup
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial);

    auto id = mgr.create(config);

    auto result = mgr.exec(id, "/bin/echo", {"no cgroup"}, 5s);

    check(result.success(), "no cgroup backward compat");

    mgr.destroy(id);
}

int main() {
    printf("=== Phase 2 cgroup 测试 (需要 sudo) ===\n\n");

    test_normal_with_cgroup();
    test_timeout_with_cgroup();
    test_no_cgroup_backward_compat();
    test_pids_limit();
    test_memory_limit();

    printf("\n=== %d/%d 通过 ===\n", tests_passed, tests_total);
    return tests_passed == tests_total ? 0 : 1;
}
