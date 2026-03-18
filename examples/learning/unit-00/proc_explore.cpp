// Unit 00 - 实验 3: 探索 /proc 虚拟文件系统
// 演示：/proc 不是磁盘上的文件，而是内核动态生成的进程信息窗口
//
// 编译运行：
//   g++ -std=c++20 -o proc_explore proc_explore.cpp && ./proc_explore

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unistd.h>

// 读取文件内容（通用辅助函数）
std::string read_file(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) {
        return "(无法打开: " + path + ")";
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// 读取文件的第一行
std::string read_first_line(const std::string& path) {
    std::ifstream f(path);
    std::string line;
    if (f.is_open()) {
        std::getline(f, line);
    }
    return line;
}

int main() {
    pid_t my_pid = getpid();
    printf("=== /proc 虚拟文件系统探索 ===\n\n");

    // 1. /proc/self — 指向当前进程自己
    printf("--- 1. /proc/self/status (进程状态) ---\n");
    std::string status = read_file("/proc/self/status");
    // 只打印前几行
    std::istringstream ss(status);
    std::string line;
    int count = 0;
    while (std::getline(ss, line) && count < 8) {
        printf("  %s\n", line.c_str());
        count++;
    }
    printf("  ... (更多字段省略)\n");

    // 2. /proc/self/cmdline — 启动命令
    printf("\n--- 2. /proc/self/cmdline (启动命令行) ---\n");
    std::string cmdline = read_file("/proc/self/cmdline");
    // cmdline 中参数以 \0 分隔，替换为空格方便显示
    for (char& c : cmdline) {
        if (c == '\0') c = ' ';
    }
    printf("  %s\n", cmdline.c_str());

    // 3. /proc/self/maps — 内存映射（截取前 5 行）
    printf("\n--- 3. /proc/self/maps (内存映射, 前 5 行) ---\n");
    std::ifstream maps("/proc/self/maps");
    count = 0;
    while (std::getline(maps, line) && count < 5) {
        printf("  %s\n", line.c_str());
        count++;
    }
    printf("  ... (更多映射省略)\n");

    // 4. /proc/self/fd — 打开的文件描述符
    printf("\n--- 4. 当前打开的文件描述符 ---\n");
    printf("  PID = %d\n", my_pid);
    char fd_path[256];
    for (int fd = 0; fd < 10; fd++) {
        char link_target[256] = {};
        snprintf(fd_path, sizeof(fd_path), "/proc/self/fd/%d", fd);
        ssize_t len = readlink(fd_path, link_target, sizeof(link_target) - 1);
        if (len > 0) {
            link_target[len] = '\0';
            printf("  fd %d → %s\n", fd, link_target);
        }
    }

    // 5. /proc/meminfo — 系统内存信息（前 3 行）
    printf("\n--- 5. /proc/meminfo (系统内存, 前 3 行) ---\n");
    std::ifstream meminfo("/proc/meminfo");
    count = 0;
    while (std::getline(meminfo, line) && count < 3) {
        printf("  %s\n", line.c_str());
        count++;
    }

    // 6. /proc/uptime
    printf("\n--- 6. /proc/uptime (系统运行时间) ---\n");
    printf("  %s\n", read_first_line("/proc/uptime").c_str());
    printf("  (第一个数 = 秒数, 第二个数 = 所有 CPU 空闲总秒数)\n");

    printf("\n=== 关键理解 ===\n");
    printf("  /proc 不是磁盘文件！它是内核的 \"窗口\"。\n");
    printf("  读取 /proc/self/status 时，内核实时生成内容返回给你。\n");
    printf("  容器要做 PID 隔离，就需要重新挂载 /proc，让容器只看到自己的进程。\n");

    return 0;
}
