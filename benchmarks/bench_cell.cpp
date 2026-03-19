/// @file bench_cell.cpp
/// @brief Cell 库性能基准测试 + 压力测试
/// 支持 root 和 rootless 模式运行
///
/// 测试项目：
/// B1. 容器创建延迟（无池 vs 有池）
/// B2. exec 执行开销（None vs Partial vs Full 隔离级别）
/// B3. 资源统计精度（memory.peak / cpu_time / wall_time）
/// B4. 压力测试 — 快速连续创建/执行/销毁
/// B5. cgroup 操作开销（create + set_limits + attach + destroy）
/// B6. 吞吐量测试 — N 次 exec 总耗时

#include <cell/cell.hpp>
#include <cell/config.hpp>
#include <cell/errors.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <numeric>
#include <string>
#include <vector>

using namespace cell;
using namespace std::chrono;
using namespace std::chrono_literals;

static bool g_has_cgroup = false;

static bool detect_cgroup() {
    // Try the default root cgroup path
    if (access("/sys/fs/cgroup/cell", W_OK) == 0) return true;
    // Check user-delegated cgroup
    char path[256];
    snprintf(path, sizeof(path), "/sys/fs/cgroup/user.slice/user-%d.slice", getuid());
    if (access(path, W_OK) == 0) return true;
    return false;
}

// ============================================================
// 辅助工具
// ============================================================

struct BenchResult {
    std::string name;
    std::vector<double> samples_us;  // 每次采样的微秒数
    double min_us = 0, max_us = 0, avg_us = 0, median_us = 0, p95_us = 0;
    double stddev_us = 0;

    void compute() {
        if (samples_us.empty()) return;
        std::sort(samples_us.begin(), samples_us.end());
        min_us = samples_us.front();
        max_us = samples_us.back();
        avg_us = std::accumulate(samples_us.begin(), samples_us.end(), 0.0) /
                 static_cast<double>(samples_us.size());
        median_us = samples_us[samples_us.size() / 2];
        p95_us = samples_us[static_cast<size_t>(samples_us.size() * 0.95)];

        double variance = 0;
        for (double s : samples_us) {
            variance += (s - avg_us) * (s - avg_us);
        }
        stddev_us = std::sqrt(variance / static_cast<double>(samples_us.size()));
    }

    void print() const {
        printf("  %-40s  N=%-4zu  avg=%.0f  median=%.0f  p95=%.0f  "
               "min=%.0f  max=%.0f  stddev=%.0f (us)\n",
               name.c_str(), samples_us.size(), avg_us, median_us,
               p95_us, min_us, max_us, stddev_us);
    }

    // 输出 markdown 表格行
    std::string markdown_row() const {
        char buf[256];
        snprintf(buf, sizeof(buf),
                 "| %-38s | %4zu | %8.0f | %8.0f | %8.0f | %8.0f | %8.0f |",
                 name.c_str(), samples_us.size(), avg_us, median_us,
                 p95_us, min_us, max_us);
        return buf;
    }
};

static double elapsed_us(steady_clock::time_point start,
                         steady_clock::time_point end) {
    return static_cast<double>(
        duration_cast<microseconds>(end - start).count());
}

// ============================================================
// B1. 容器创建延迟
// ============================================================

static BenchResult bench_create_no_pool(int iterations) {
    BenchResult result;
    result.name = "B1a. create (no pool)";

    CellManager::Options opts;
    if (g_has_cgroup) opts.cgroup_root = "/sys/fs/cgroup/cell";
    opts.pool_size = 0;
    CellManager mgr(opts);
    auto config = CellConfig().isolation(IsolationLevel::None).rootless(RootlessMode::Auto);

    for (int i = 0; i < iterations; ++i) {
        auto t0 = steady_clock::now();
        auto id = mgr.create(config);
        auto t1 = steady_clock::now();
        result.samples_us.push_back(elapsed_us(t0, t1));
        mgr.destroy(id);
    }
    result.compute();
    return result;
}

static BenchResult bench_create_with_pool(int iterations) {
    BenchResult result;
    result.name = "B1b. create (pool_size=100)";

    CellManager::Options opts;
    if (g_has_cgroup) opts.cgroup_root = "/sys/fs/cgroup/cell";
    opts.pool_size = 100;
    CellManager mgr(opts);
    auto config = CellConfig().isolation(IsolationLevel::None).rootless(RootlessMode::Auto);

    for (int i = 0; i < iterations; ++i) {
        auto t0 = steady_clock::now();
        auto id = mgr.create(config);
        auto t1 = steady_clock::now();
        result.samples_us.push_back(elapsed_us(t0, t1));
        mgr.destroy(id);
    }
    result.compute();
    return result;
}

// ============================================================
// B2. exec 执行开销（隔离级别对比）
// ============================================================

static BenchResult bench_exec_isolation(IsolationLevel level, const char* label,
                                        int iterations, bool use_cgroup) {
    BenchResult result;
    result.name = std::string("B2. exec ") + label;

    CellManager::Options opts;
    opts.cgroup_root = use_cgroup ? "/sys/fs/cgroup/cell" : "";
    CellManager mgr(opts);

    auto config = CellConfig().isolation(level).rootless(RootlessMode::Auto);
    if (use_cgroup) {
        config.memory_mb(64).max_pids(32);
    }

    for (int i = 0; i < iterations; ++i) {
        auto id = mgr.create(config);
        auto t0 = steady_clock::now();
        auto r = mgr.exec(id, "/bin/true", {}, 10s);
        auto t1 = steady_clock::now();
        result.samples_us.push_back(elapsed_us(t0, t1));

        if (r.exit_code != 0) {
            printf("  [WARN] exec failed: exit=%d reason=%d\n",
                   r.exit_code, static_cast<int>(r.reason));
        }
        mgr.destroy(id);
    }
    result.compute();
    return result;
}

// ============================================================
// B3. 资源统计精度
// ============================================================

struct ResourceAccuracyResult {
    std::string name;
    double expected;
    double measured_avg;
    double error_percent;
    std::string unit;
};

static std::vector<ResourceAccuracyResult> bench_resource_accuracy(int iterations) {
    std::vector<ResourceAccuracyResult> results;

    CellManager::Options opts;
    if (g_has_cgroup) opts.cgroup_root = "/sys/fs/cgroup/cell";
    CellManager mgr(opts);

    // B3a. wall_time 精度 — sleep 0.2s 应该 ~200ms
    {
        std::vector<double> wall_samples;
        for (int i = 0; i < iterations; ++i) {
            auto config = CellConfig().isolation(IsolationLevel::Partial).memory_mb(32).rootless(RootlessMode::Auto);
            auto id = mgr.create(config);
            auto r = mgr.exec(id, "/bin/sleep", {"0.2"}, 10s);
            wall_samples.push_back(static_cast<double>(r.usage.wall_time_us));
            mgr.destroy(id);
        }
        double avg = std::accumulate(wall_samples.begin(), wall_samples.end(), 0.0) /
                     static_cast<double>(wall_samples.size());
        double expected = 200000.0; // 200ms
        results.push_back({
            "B3a. wall_time (sleep 0.2s)",
            expected, avg,
            std::abs(avg - expected) / expected * 100.0,
            "us"
        });
    }

    // B3b. peak_memory 精度 — 分配 8MB
    {
        std::vector<double> mem_samples;
        for (int i = 0; i < iterations; ++i) {
            auto config = CellConfig().isolation(IsolationLevel::Partial).memory_mb(64).rootless(RootlessMode::Auto);
            auto id = mgr.create(config);
            auto r = mgr.exec(id, "/bin/sh",
                              {"-c", "python3 -c 'x = bytearray(8 * 1024 * 1024); import time; time.sleep(0.1)'"}, 10s);
            mem_samples.push_back(static_cast<double>(r.usage.peak_memory_bytes));
            mgr.destroy(id);
        }
        double avg = std::accumulate(mem_samples.begin(), mem_samples.end(), 0.0) /
                     static_cast<double>(mem_samples.size());
        double expected = 8.0 * 1024 * 1024;
        // peak_memory 包含进程自身开销，所以 measured > expected
        results.push_back({
            "B3b. peak_memory (alloc 8MB)",
            expected, avg,
            std::abs(avg - expected) / expected * 100.0,
            "bytes"
        });
    }

    // B3c. cpu_time 精度 — busy loop ~100ms
    {
        std::vector<double> cpu_samples;
        for (int i = 0; i < iterations; ++i) {
            auto config = CellConfig().isolation(IsolationLevel::Partial).memory_mb(32).rootless(RootlessMode::Auto);
            auto id = mgr.create(config);
            auto r = mgr.exec(id, "/bin/sh",
                              {"-c", "python3 -c '"
                               "import time; t=time.time()\n"
                               "while time.time()-t < 0.1: pass\n"
                               "'"}, 10s);
            cpu_samples.push_back(static_cast<double>(r.usage.cpu_time_us));
            mgr.destroy(id);
        }
        double avg = std::accumulate(cpu_samples.begin(), cpu_samples.end(), 0.0) /
                     static_cast<double>(cpu_samples.size());
        double expected = 100000.0; // 100ms
        results.push_back({
            "B3c. cpu_time (busy 100ms)",
            expected, avg,
            std::abs(avg - expected) / expected * 100.0,
            "us"
        });
    }

    return results;
}

// ============================================================
// B4. 压力测试 — 快速创建/执行/销毁
// ============================================================

static BenchResult bench_stress_rapid_cycle(int iterations) {
    BenchResult result;
    result.name = "B4. stress: create+exec+destroy";

    CellManager::Options opts;
    if (g_has_cgroup) opts.cgroup_root = "/sys/fs/cgroup/cell";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .memory_mb(32)
                      .max_pids(16)
                      .rootless(RootlessMode::Auto);

    auto total_start = steady_clock::now();
    int failures = 0;

    for (int i = 0; i < iterations; ++i) {
        auto t0 = steady_clock::now();

        auto id = mgr.create(config);
        auto r = mgr.exec(id, "/bin/echo", {"stress"}, 5s);
        mgr.destroy(id);

        auto t1 = steady_clock::now();
        result.samples_us.push_back(elapsed_us(t0, t1));

        if (r.exit_code != 0) failures++;
    }

    auto total_end = steady_clock::now();
    result.compute();

    double total_ms = elapsed_us(total_start, total_end) / 1000.0;
    double throughput = static_cast<double>(iterations) / (total_ms / 1000.0);

    printf("  Stress: %d cycles in %.0f ms (%.1f ops/sec, %d failures)\n",
           iterations, total_ms, throughput, failures);

    return result;
}

// ============================================================
// B5. cgroup 操作开销
// ============================================================

static BenchResult bench_cgroup_overhead(int iterations) {
    BenchResult result;
    result.name = "B5. cgroup overhead (per exec)";

    // exec with cgroup
    CellManager::Options opts_cg;
    if (g_has_cgroup) opts_cg.cgroup_root = "/sys/fs/cgroup/cell";
    CellManager mgr_cg(opts_cg);

    auto config_cg = CellConfig()
                         .isolation(IsolationLevel::Partial)
                         .memory_mb(64)
                         .max_pids(32)
                         .rootless(RootlessMode::Auto);

    std::vector<double> with_cg;
    for (int i = 0; i < iterations; ++i) {
        auto id = mgr_cg.create(config_cg);
        auto t0 = steady_clock::now();
        mgr_cg.exec(id, "/bin/true", {}, 10s);
        auto t1 = steady_clock::now();
        with_cg.push_back(elapsed_us(t0, t1));
        mgr_cg.destroy(id);
    }

    // exec without cgroup
    CellManager::Options opts_no;
    opts_no.cgroup_root = "";
    CellManager mgr_no(opts_no);
    auto config_no = CellConfig().isolation(IsolationLevel::Partial).rootless(RootlessMode::Auto);

    std::vector<double> without_cg;
    for (int i = 0; i < iterations; ++i) {
        auto id = mgr_no.create(config_no);
        auto t0 = steady_clock::now();
        mgr_no.exec(id, "/bin/true", {}, 10s);
        auto t1 = steady_clock::now();
        without_cg.push_back(elapsed_us(t0, t1));
        mgr_no.destroy(id);
    }

    double avg_with = std::accumulate(with_cg.begin(), with_cg.end(), 0.0) /
                      static_cast<double>(with_cg.size());
    double avg_without = std::accumulate(without_cg.begin(), without_cg.end(), 0.0) /
                         static_cast<double>(without_cg.size());
    double overhead = avg_with - avg_without;

    // 把 overhead 放入 result
    for (int i = 0; i < iterations; ++i) {
        result.samples_us.push_back(with_cg[i] - without_cg[i]);
    }
    result.compute();

    printf("  cgroup overhead: avg_with=%.0f avg_without=%.0f delta=%.0f us\n",
           avg_with, avg_without, overhead);

    return result;
}

// ============================================================
// B6. 吞吐量测试
// ============================================================

static void bench_throughput(int iterations) {
    CellManager::Options opts;
    if (g_has_cgroup) opts.cgroup_root = "/sys/fs/cgroup/cell";
    CellManager mgr(opts);

    auto config = CellConfig()
                      .isolation(IsolationLevel::Partial)
                      .memory_mb(32)
                      .max_pids(16)
                      .rootless(RootlessMode::Auto);

    // 预创建所有容器
    std::vector<std::string> ids;
    for (int i = 0; i < iterations; ++i) {
        ids.push_back(mgr.create(config));
    }

    auto t0 = steady_clock::now();
    int success = 0;
    for (const auto& id : ids) {
        auto r = mgr.exec(id, "/bin/true", {}, 5s);
        if (r.exit_code == 0) success++;
    }
    auto t1 = steady_clock::now();

    double total_ms = elapsed_us(t0, t1) / 1000.0;
    double throughput = static_cast<double>(iterations) / (total_ms / 1000.0);

    printf("  B6. Throughput: %d/%d execs in %.0f ms = %.1f exec/sec\n",
           success, iterations, total_ms, throughput);

    mgr.destroy_all();
}

// ============================================================
// main — 运行所有 Benchmark
// ============================================================

int main() {
    printf("============================================================\n");
    printf("  Cell Library Benchmark Suite\n");
    printf("============================================================\n\n");

    g_has_cgroup = detect_cgroup();
    bool is_root = (getuid() == 0);
    printf("  Mode: %s | cgroup: %s\n\n",
           is_root ? "root" : "rootless",
           g_has_cgroup ? "available" : "unavailable");

    std::vector<BenchResult> all_results;
    std::vector<ResourceAccuracyResult> accuracy_results;

    // ---- B1: 创建延迟 ----
    printf("[B1] Container Creation Latency\n");
    auto b1a = bench_create_no_pool(100);
    b1a.print();
    all_results.push_back(b1a);

    auto b1b = bench_create_with_pool(100);
    b1b.print();
    all_results.push_back(b1b);
    printf("\n");

    // ---- B2: 隔离级别执行开销 ----
    printf("[B2] Exec Overhead by Isolation Level\n");
    auto b2a = bench_exec_isolation(IsolationLevel::None, "None", 20, false);
    b2a.print();
    all_results.push_back(b2a);

    auto b2b = bench_exec_isolation(IsolationLevel::Partial, "Partial", 20, true);
    b2b.print();
    all_results.push_back(b2b);

    auto b2c = bench_exec_isolation(IsolationLevel::Partial, "Partial (no cgroup)", 20, false);
    b2c.name = "B2. exec Partial (no cgroup)";
    b2c.print();
    all_results.push_back(b2c);
    printf("\n");

    // ---- B3: 资源统计精度 ----
    printf("[B3] Resource Usage Accuracy\n");
    if (g_has_cgroup) {
        accuracy_results = bench_resource_accuracy(5);
        for (const auto& r : accuracy_results) {
            printf("  %-38s  expected=%.0f  measured=%.0f  error=%.1f%%  (%s)\n",
                   r.name.c_str(), r.expected, r.measured_avg,
                   r.error_percent, r.unit.c_str());
        }
    } else {
        printf("  [SKIP] cgroup unavailable — B3b/B3c memory/cpu accuracy skipped\n");
        // Still run B3a (wall_time) which doesn't need cgroup
        CellManager::Options opts_b3;
        CellManager mgr_b3(opts_b3);
        std::vector<double> wall_samples;
        for (int i = 0; i < 5; ++i) {
            auto config = CellConfig().isolation(IsolationLevel::Partial).rootless(RootlessMode::Auto);
            auto id = mgr_b3.create(config);
            auto r = mgr_b3.exec(id, "/bin/sleep", {"0.2"}, 10s);
            wall_samples.push_back(static_cast<double>(r.usage.wall_time_us));
            mgr_b3.destroy(id);
        }
        double avg = std::accumulate(wall_samples.begin(), wall_samples.end(), 0.0) / 5.0;
        double expected = 200000.0;
        accuracy_results.push_back({"B3a. wall_time (sleep 0.2s)", expected, avg,
                                     std::abs(avg - expected) / expected * 100.0, "us"});
        printf("  %-38s  expected=%.0f  measured=%.0f  error=%.1f%%  (%s)\n",
               accuracy_results.back().name.c_str(), expected, avg,
               accuracy_results.back().error_percent, "us");
    }
    printf("\n");

    // ---- B4: 压力测试 ----
    printf("[B4] Stress Test: Rapid Create/Exec/Destroy\n");
    auto b4 = bench_stress_rapid_cycle(50);
    b4.print();
    all_results.push_back(b4);
    printf("\n");

    // ---- B5: cgroup 开销 ----
    printf("[B5] cgroup Overhead per Exec\n");
    if (g_has_cgroup) {
        auto b5 = bench_cgroup_overhead(20);
        b5.print();
        all_results.push_back(b5);
    } else {
        printf("  [SKIP] cgroup unavailable\n");
    }
    printf("\n");

    // ---- B6: 吞吐量 ----
    printf("[B6] Throughput (sequential exec)\n");
    bench_throughput(50);
    printf("\n");

    // ---- 汇总表 ----
    printf("============================================================\n");
    printf("  Summary Table (Markdown)\n");
    printf("============================================================\n\n");

    printf("| Benchmark                                | N    |  avg(us) |  med(us) |  p95(us) |  min(us) |  max(us) |\n");
    printf("|:-----------------------------------------|-----:|---------:|---------:|---------:|---------:|---------:|\n");
    for (const auto& r : all_results) {
        printf("%s\n", r.markdown_row().c_str());
    }
    printf("\n");

    printf("| Accuracy Test                            |   Expected |   Measured |   Error%% |\n");
    printf("|:-----------------------------------------|-----------:|-----------:|---------:|\n");
    for (const auto& r : accuracy_results) {
        printf("| %-38s | %10.0f | %10.0f | %6.1f%% |\n",
               r.name.c_str(), r.expected, r.measured_avg, r.error_percent);
    }
    printf("\n");

    printf("=== Benchmark complete ===\n");
    return 0;
}
