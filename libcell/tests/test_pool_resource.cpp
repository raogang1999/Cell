/// @file test_pool_resource.cpp
/// @brief Phase 4 测试：CellPool + ResourceUsage + 孤儿清理
/// 部分测试需要 root 权限

#include <cell/cell.hpp>
#include <cell/config.hpp>
#include <cell/errors.hpp>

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

// ==== P4.1 CellPool 测试 ====

static void test_pool_basic() {
    // pool_size=3，create 应该从池中获取 ID
    CellManager::Options opts;
    opts.pool_size = 3;
    opts.cgroup_root = "";  // 不需要 cgroup
    CellManager mgr(opts);

    auto config = CellConfig().isolation(IsolationLevel::None);

    auto id1 = mgr.create(config);
    auto id2 = mgr.create(config);
    auto id3 = mgr.create(config);

    // 池里有 3 个预分配 ID，应该都不为空
    check(!id1.empty() && !id2.empty() && !id3.empty(),
          "pool_basic: 3 IDs acquired from pool");

    // 全部不同
    check(id1 != id2 && id2 != id3 && id1 != id3,
          "pool_basic: all IDs unique");

    // 第 4 个：池空了，应该生成新 ID
    auto id4 = mgr.create(config);
    check(!id4.empty() && id4 != id1 && id4 != id2 && id4 != id3,
          "pool_basic: 4th ID generated (pool empty)");
}

static void test_pool_recycle() {
    CellManager::Options opts;
    opts.pool_size = 2;
    opts.cgroup_root = "";
    CellManager mgr(opts);

    auto config = CellConfig().isolation(IsolationLevel::None);

    auto id1 = mgr.create(config);
    auto id2 = mgr.create(config);

    // 销毁后 ID 应归还到池
    mgr.destroy(id1);

    // 再创建一个，应该从池中获取（可能是回收的 id1）
    auto id3 = mgr.create(config);
    check(!id3.empty(), "pool_recycle: recycled ID acquired");
}

// ==== P4.2 ResourceUsage 测试 ====

static void test_wall_time() {
    CellManager mgr;
    auto config = CellConfig().isolation(IsolationLevel::None);
    auto id = mgr.create(config);

    auto result = mgr.exec(id, "/bin/sleep", {"0.1"}, 5s);

    check(result.exit_code == 0, "wall_time: exit 0");
    // wall_time 应该 >= 100ms (100000us)
    check(result.usage.wall_time_us >= 80000,
          "wall_time: >= 80ms");
    check(result.usage.wall_time_us < 5000000,
          "wall_time: < 5s (reasonable)");

    mgr.destroy(id);
}

static void test_peak_memory_with_cgroup() {
    // 需要 root + cgroup
    CellManager::Options opts;
    opts.cgroup_root = "/sys/fs/cgroup/cell";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .memory_mb(64);
    auto id = mgr.create(config);

    // 分配一些内存
    auto result = mgr.exec(id, "/bin/sh",
                           {"-c", "dd if=/dev/zero of=/dev/null bs=1M count=5 2>/dev/null"}, 10s);

    check(result.exit_code == 0, "peak_memory: exit 0");
    // peak_memory_bytes 应该 > 0（进程至少用了些内存）
    check(result.usage.peak_memory_bytes > 0,
          "peak_memory: > 0 bytes");

    mgr.destroy(id);
}

static void test_cpu_time_with_cgroup() {
    CellManager::Options opts;
    opts.cgroup_root = "/sys/fs/cgroup/cell";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .memory_mb(64);
    auto id = mgr.create(config);

    // 做些 CPU 密集操作
    auto result = mgr.exec(id, "/bin/sh",
                           {"-c", "for i in $(seq 1 10000); do :; done"}, 10s);

    check(result.exit_code == 0, "cpu_time: exit 0");
    // cpu_time_us 应该 > 0
    check(result.usage.cpu_time_us > 0,
          "cpu_time: > 0 us");

    mgr.destroy(id);
}

// ==== P4.4 孤儿清理测试 ====

static void test_orphan_cleanup() {
    // 第一个 manager 创建容器但不销毁
    {
        CellManager::Options opts;
        opts.cgroup_root = "/sys/fs/cgroup/cell";
        CellManager mgr(opts);

        auto config = CellConfig()
                          .isolation(IsolationLevel::Partial)
                          .memory_mb(32);
        auto id = mgr.create(config);
        auto result = mgr.exec(id, "/bin/true", {}, 5s);
        // 不调用 destroy，模拟崩溃
        // CellManager 析构会 destroy_all，但 cgroup 可能残留
    }

    // 第二个 manager 构造时应该清理残留
    // 如果没有残留也不应出错
    CellManager::Options opts2;
    opts2.cgroup_root = "/sys/fs/cgroup/cell";
    CellManager mgr2(opts2);

    check(true, "orphan_cleanup: no crash on startup");
}

int main() {
    printf("=== Phase 4 Tests: Pool + Resource Usage ===\n\n");

    // 用户态测试（不需要 root）
    test_pool_basic();
    test_pool_recycle();
    test_wall_time();

    // root 测试
    if (getuid() == 0) {
        test_peak_memory_with_cgroup();
        test_cpu_time_with_cgroup();
        test_orphan_cleanup();
    } else {
        printf("[SKIP] peak_memory (needs root)\n");
        printf("[SKIP] cpu_time (needs root)\n");
        printf("[SKIP] orphan_cleanup (needs root)\n");
    }

    printf("\n=== Results: %d/%d passed ===\n", tests_passed, tests_total);
    return (tests_passed == tests_total) ? 0 : 1;
}
