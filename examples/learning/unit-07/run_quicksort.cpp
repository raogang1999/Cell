/// @file run_quicksort.cpp
/// @brief 用 Cell 容器运行 Python 快速排序 — 演示接口易用性
/// 使用方法: sudo ./u07_run_quicksort
///
/// 展示 Cell API 的典型 4 步工作流:
///   1. CellManager mgr(opts)   — 初始化管理器
///   2. mgr.create(config)      — 创建容器
///   3. mgr.exec(id, cmd, args) — 执行命令
///   4. mgr.destroy(id)         — 销毁容器

#include <cell/cell.hpp>
#include <cstdio>

using namespace cell;
using namespace std::chrono_literals;

int main() {
    printf("=== Cell Container: Python QuickSort Demo ===\n\n");

    // ---- Step 1: 初始化管理器 ----
    CellManager::Options opts;
    opts.cgroup_root = "/sys/fs/cgroup/cell";
    CellManager mgr(opts);

    // ---- Step 2: 创建容器（Builder 链式配置）----
    auto config = CellConfig()
        .isolation(IsolationLevel::Partial)  // PID + Mount 隔离
        .memory_mb(64)                       // 内存限制 64MB
        .max_pids(32)                        // 最多 32 个进程
        .cpu(50);                            // CPU 限制 50%

    auto cell_id = mgr.create(config);
    printf("[1] Container created: %s\n", cell_id.c_str());

    // ---- Step 3: 执行 Python 脚本文件 ----
    // 这里使用主机绝对路径，便于把算法代码单独维护为 quicksort.py。
    const char* script_path =
        "/home/rao/workspace/Cell/examples/learning/unit-07/quicksort.py";

    printf("[2] Executing quicksort.py in container...\n\n");
    auto result =
        mgr.exec(cell_id, "/usr/bin/python3", {script_path}, 10s);

    // ---- Step 4: 查看结果 ----
    printf("--- stdout ---\n%s", result.stdout_data.c_str());
    if (!result.stderr_data.empty()) {
        printf("--- stderr ---\n%s", result.stderr_data.c_str());
    }

    printf("\n[3] Execution summary:\n");
    printf("    exit_code:   %d\n", result.exit_code);
    printf("    reason:      %s\n",
           result.success() ? "Normal" :
           result.oom()     ? "OOM Killed" :
           result.timeout() ? "Timeout" : "Other");
    printf("    wall_time:   %.2f ms\n", result.usage.wall_time_us / 1000.0);
    printf("    cpu_time:    %.2f ms\n", result.usage.cpu_time_us / 1000.0);
    printf("    peak_memory: %.2f MB\n", result.usage.peak_memory_bytes / 1048576.0);

    // ---- Step 5: 销毁容器 ----
    mgr.destroy(cell_id);
    printf("\n[4] Container %s destroyed.\n", cell_id.c_str());

    return result.success() ? 0 : 1;
}
