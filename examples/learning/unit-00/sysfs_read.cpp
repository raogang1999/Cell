// Unit 00 - 实验 4: 读取 /sys 虚拟文件系统
// 演示：/sys 是 sysfs，暴露内核对象（设备、模块、cgroup 等）
//       容器中的 cgroup 资源限制就是通过写 /sys/fs/cgroup/ 下的文件实现的
//
// 编译运行：
//   g++ -std=c++20 -o sysfs_read sysfs_read.cpp && ./sysfs_read

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

std::string read_first_line(const std::string& path) {
    std::ifstream f(path);
    std::string line;
    if (f.is_open()) {
        std::getline(f, line);
    }
    return line;
}

int main() {
    printf("=== /sys 虚拟文件系统 (sysfs) 探索 ===\n\n");

    // 1. 检测 cgroup 版本
    printf("--- 1. cgroup 版本检测 ---\n");
    if (fs::exists("/sys/fs/cgroup/cgroup.controllers")) {
        printf("  ✓ cgroup v2（统一层级）\n");
        printf("  可用控制器: %s\n",
               read_first_line("/sys/fs/cgroup/cgroup.controllers").c_str());
    } else if (fs::exists("/sys/fs/cgroup/memory/")) {
        printf("  △ cgroup v1（旧的分层式）\n");
    } else {
        printf("  ✗ 未检测到 cgroup\n");
    }

    // 2. 当前进程的 cgroup 归属
    printf("\n--- 2. 当前进程的 cgroup 归属 ---\n");
    printf("  %s\n", read_first_line("/proc/self/cgroup").c_str());
    printf("  (格式: hierarchy-ID:controller-list:cgroup-path)\n");

    // 3. /sys/fs/cgroup 顶层目录浏览
    printf("\n--- 3. /sys/fs/cgroup/ 顶层内容 ---\n");
    int count = 0;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator("/sys/fs/cgroup/", ec)) {
        if (count >= 15) {
            printf("  ... (更多文件省略)\n");
            break;
        }
        std::string name = entry.path().filename().string();
        if (entry.is_directory()) {
            printf("  📁 %s/\n", name.c_str());
        } else {
            printf("  📄 %s\n", name.c_str());
        }
        count++;
    }

    // 4. 系统内存限制信息 (cgroup v2)
    printf("\n--- 4. 当前 cgroup 内存信息 ---\n");
    if (fs::exists("/sys/fs/cgroup/memory.current")) {
        printf("  memory.current = %s bytes\n",
               read_first_line("/sys/fs/cgroup/memory.current").c_str());
    }
    if (fs::exists("/sys/fs/cgroup/memory.max")) {
        printf("  memory.max     = %s\n",
               read_first_line("/sys/fs/cgroup/memory.max").c_str());
        printf("  ('max' 表示不限制)\n");
    }

    // 5. 主机名来源
    printf("\n--- 5. 内核信息 ---\n");
    if (fs::exists("/sys/kernel/hostname")) {
        printf("  hostname = %s\n",
               read_first_line("/sys/kernel/hostname").c_str());
    }
    if (fs::exists("/sys/kernel/osrelease")) {
        printf("  kernel   = %s\n",
               read_first_line("/sys/kernel/osrelease").c_str());
    }

    printf("\n=== 关键理解 ===\n");
    printf("  /sys/fs/cgroup/ 下的文件就是 cgroup 的 \"控制面板\"。\n");
    printf("  容器的资源限制 = 创建子目录 + 往文件里写限制值 + 把进程 PID 写入。\n");
    printf("  这就是 Cell 库 CgroupManager 要做的事！\n");

    return 0;
}
