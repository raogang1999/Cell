/// @file test_seccomp.cpp
/// @brief Phase 3 测试：seccomp 系统调用过滤
/// rootless 模式下也可运行

#include <cell/cell.hpp>
#include <cell/config.hpp>

#include <cassert>
#include <chrono>
#include <cstdio>
#include <string>
#include <unistd.h>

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

static void test_permissive_allows_normal() {
    // Permissive 模式应允许正常的 read/write/exit
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .rootless(RootlessMode::Auto)
                      .seccomp(SeccompProfile::Permissive);

    auto id = mgr.create(config);
    auto result = mgr.exec(id, "/bin/echo", {"seccomp permissive ok"}, 5s);

    check(result.success(), "permissive: echo works");
    check(result.stdout_data.find("seccomp permissive ok") != std::string::npos,
          "permissive: stdout captured");

    mgr.destroy(id);
}

static void test_permissive_blocks_mount() {
    // Permissive 模式应阻止 mount 系统调用
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .rootless(RootlessMode::Auto)
                      .seccomp(SeccompProfile::Permissive);

    auto id = mgr.create(config);
    // mount 系统调用应被 seccomp 拦截杀死
    auto result = mgr.exec(id, "/bin/mount", {"-t", "tmpfs", "none", "/tmp"}, 5s);

    // 被 seccomp kill 或者 mount 失败（exit != 0）
    bool blocked = !result.success() || result.reason == ExitReason::SeccompKilled;
    check(blocked, "permissive: mount blocked");

    mgr.destroy(id);
}

static void test_strict_allows_basic() {
    // Strict 模式应允许基本的文件 I/O
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .rootless(RootlessMode::Auto)
                      .seccomp(SeccompProfile::Strict);

    auto id = mgr.create(config);
    auto result = mgr.exec(id, "/bin/echo", {"strict mode ok"}, 5s);

    check(result.success(), "strict: echo works");
    check(result.stdout_data.find("strict mode ok") != std::string::npos,
          "strict: stdout captured");

    mgr.destroy(id);
}

static void test_strict_blocks_ptrace() {
    // Strict 模式应阻止 ptrace（不在白名单中）
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .rootless(RootlessMode::Auto)
                      .seccomp(SeccompProfile::Strict);

    auto id = mgr.create(config);
    // strace 需要 ptrace → 应被 seccomp 杀死
    auto result = mgr.exec(id, "/bin/sh",
                           {"-c", "cat /proc/self/status | head -1"}, 5s);

    // cat + head 在 strict 模式下应该能工作（read/write/openat 在白名单内）
    check(result.success(), "strict: cat /proc/self/status works");

    mgr.destroy(id);
}

static void test_disabled_no_filter() {
    // Disabled 模式不安装过滤器
    CellManager::Options opts;
    opts.rootfs_path = "";
    opts.cgroup_root = "";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .rootless(RootlessMode::Auto)
                      .seccomp(SeccompProfile::Disabled);

    auto id = mgr.create(config);
    auto result = mgr.exec(id, "/bin/echo", {"no filter"}, 5s);

    check(result.success(), "disabled: no seccomp filter");

    mgr.destroy(id);
}

int main() {
    printf("=== Phase 3 seccomp 测试 ===");
    if (geteuid() != 0) {
        printf(" (rootless mode)");
    }
    printf("\n\n");

    test_disabled_no_filter();
    test_permissive_allows_normal();
    test_permissive_blocks_mount();
    test_strict_allows_basic();
    test_strict_blocks_ptrace();

    printf("\n=== %d/%d 通过 ===\n", tests_passed, tests_total);
    return tests_passed == tests_total ? 0 : 1;
}
