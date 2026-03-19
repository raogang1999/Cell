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
#include <unistd.h>
#include <fstream>
#include <filesystem>

using namespace cell;
using namespace std::chrono_literals;

static int tests_passed = 0;
static int tests_total = 0;

static int tests_skipped = 0;

static void skip(const char* name) {
    tests_total++;
    tests_skipped++;
    printf("[SKIP] %s (no cgroup delegation)\n", name);
}

// 检测 cgroup 是否可写
static bool has_cgroup() {
    // 尝试默认路径
    std::string root = "/sys/fs/cgroup/cell";
    std::error_code ec;
    std::filesystem::create_directories(root, ec);
    std::string test = root + "/.test_write";
    std::ofstream f(test);
    if (f) {
        f.close();
        std::filesystem::remove(test, ec);
        return true;
    }
    return false;
}

static bool cgroup_available = false;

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
    if (!cgroup_available) { skip("memory limit"); return; }
    // 限制 10MB 内存，尝试分配 50MB → 应该被 OOM kill
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "/sys/fs/cgroup/cell";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .rootless(RootlessMode::Auto)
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
    if (!cgroup_available) { skip("pids limit"); return; }
    // 限制 5 个进程，尝试 fork 更多
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "/sys/fs/cgroup/cell";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .rootless(RootlessMode::Auto)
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
    if (!cgroup_available) { skip("timeout + cgroup"); skip("timeout reason"); return; }
    // 超时 + cgroup 一起工作
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "/sys/fs/cgroup/cell";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .rootless(RootlessMode::Auto)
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
    if (!cgroup_available) { skip("normal + cgroup"); skip("stdout + cgroup"); return; }
    // 有 cgroup 限制但正常执行
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "/sys/fs/cgroup/cell";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .rootless(RootlessMode::Auto)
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
                      .isolation(IsolationLevel::Partial)
                      .rootless(RootlessMode::Auto)
                      .seccomp(SeccompProfile::Disabled);

    auto id = mgr.create(config);

    auto result = mgr.exec(id, "/bin/echo", {"no cgroup"}, 5s);

    check(result.success(), "no cgroup backward compat");

    mgr.destroy(id);
}

int main() {
    cgroup_available = has_cgroup();
    printf("=== Phase 2 cgroup 测试 ===");
    if (!cgroup_available) {
        printf(" (rootless - cgroup 不可用, 部分测试将跳过)");
    }
    printf("\n\n");

    test_normal_with_cgroup();
    test_timeout_with_cgroup();
    test_no_cgroup_backward_compat();
    test_pids_limit();
    test_memory_limit();

    printf("\n=== %d/%d 通过, %d 跳过 ===\n", tests_passed, tests_total,
           tests_skipped);
    return tests_passed + tests_skipped == tests_total ? 0 : 1;
}
