/// @file resource_monitor.cpp
/// @brief Unit 6 学习示例：读取 cgroup memory.peak 和 cpu.stat
/// 需要 root: sudo ./resource_monitor
/// 编译: g++ -std=c++20 -o resource_monitor resource_monitor.cpp

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;

static std::string read_cgroup_file(const std::string& path) {
    std::ifstream f(path);
    if (!f) return "(not available)";
    std::string line;
    std::getline(f, line);
    return line;
}

static uint64_t parse_cpu_stat_usage(const std::string& path) {
    std::ifstream f(path);
    if (!f) return 0;
    std::string line;
    while (std::getline(f, line)) {
        if (line.find("usage_usec ") == 0) {
            return std::stoull(line.substr(11));
        }
    }
    return 0;
}

int main() {
    printf("=== Resource Monitor Demo ===\n\n");

    const char* cg_root = "/sys/fs/cgroup/cell";
    const char* cg_name = "monitor_demo";
    std::string cg_path = std::string(cg_root) + "/" + cg_name;

    if (getuid() != 0) {
        printf("This demo requires root. Run with: sudo ./resource_monitor\n");
        return 1;
    }

    // 创建 cgroup
    mkdir(cg_root, 0755);
    // 启用控制器
    {
        std::ofstream f(std::string(cg_root) + "/cgroup.subtree_control");
        if (f) f << "+memory +cpu +pids";
    }
    mkdir(cg_path.c_str(), 0755);

    // 设置内存限制 32MB
    {
        std::ofstream f(cg_path + "/memory.max");
        if (f) f << std::to_string(32 * 1024 * 1024);
    }

    // 将自身加入 cgroup
    {
        std::ofstream f(cg_path + "/cgroup.procs");
        if (f) f << getpid();
    }

    printf("Process %d joined cgroup %s\n\n", getpid(), cg_path.c_str());

    // 分配一些内存
    volatile char* buf = new char[4 * 1024 * 1024]; // 4MB
    memset(const_cast<char*>(buf), 'A', 4 * 1024 * 1024);

    // 做些 CPU 工作
    volatile long sum = 0;
    for (int i = 0; i < 10000000; ++i) sum += i;

    // 读取资源使用
    printf("--- Resource Usage ---\n");
    printf("memory.current : %s bytes\n",
           read_cgroup_file(cg_path + "/memory.current").c_str());
    printf("memory.peak    : %s bytes\n",
           read_cgroup_file(cg_path + "/memory.peak").c_str());

    uint64_t cpu_us = parse_cpu_stat_usage(cg_path + "/cpu.stat");
    printf("cpu.stat usage : %lu us (%.3f ms)\n", cpu_us, cpu_us / 1000.0);

    printf("pids.current   : %s\n",
           read_cgroup_file(cg_path + "/pids.current").c_str());

    // 释放并读取 peak（peak 保留！）
    delete[] buf;
    printf("\nAfter free:\n");
    printf("memory.current : %s bytes (dropped)\n",
           read_cgroup_file(cg_path + "/memory.current").c_str());
    printf("memory.peak    : %s bytes (retained!)\n",
           read_cgroup_file(cg_path + "/memory.peak").c_str());

    printf("\nKey insight: memory.peak retains max value even after free.\n");
    printf("Key insight: cpu.stat usage_usec survives after child exit.\n");

    // 移出 cgroup（写入父 cgroup）
    {
        std::ofstream f(std::string(cg_root) + "/cgroup.procs");
        if (f) f << getpid();
    }
    rmdir(cg_path.c_str());
}
