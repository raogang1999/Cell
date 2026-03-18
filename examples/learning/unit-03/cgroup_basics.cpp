// examples/learning/unit-03/cgroup_basics.cpp
// 实验 2：C++ 操作 cgroup v2 — 创建、设限、读取
// 编译：cmake .. && make u03_cgroup_basics
// 运行：sudo ./examples/learning/unit-03/u03_cgroup_basics

#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

void write_cgroup(const std::string& path, const std::string& value) {
    std::ofstream f(path);
    if (!f) {
        fprintf(stderr, "  Failed to write %s: %s\n", path.c_str(),
                strerror(errno));
        return;
    }
    f << value;
    printf("  write %s = %s\n", path.c_str(), value.c_str());
}

std::string read_cgroup(const std::string& path) {
    std::ifstream f(path);
    std::string val;
    std::getline(f, val);
    return val;
}

int main() {
    const std::string cg = "/sys/fs/cgroup/cell_demo";

    printf("=== cgroup v2 基础操作 ===\n\n");

    // 1. 创建 cgroup
    if (mkdir(cg.c_str(), 0755) < 0 && errno != EEXIST) {
        perror("mkdir");
        return 1;
    }
    printf("[1] Created cgroup: %s\n", cg.c_str());

    // 2. 设置限制
    printf("[2] Setting limits:\n");
    write_cgroup(cg + "/memory.max", "52428800");  // 50MB
    write_cgroup(cg + "/pids.max", "16");           // 16 个进程

    // 3. 创建子进程并放入 cgroup
    pid_t child = fork();
    if (child == 0) {
        printf("[3] Child PID=%d\n", getpid());

        printf("[4] Limits:\n");
        printf("  memory.max     = %s\n",
               read_cgroup(cg + "/memory.max").c_str());
        printf("  pids.max       = %s\n",
               read_cgroup(cg + "/pids.max").c_str());
        printf("  memory.current = %s bytes\n",
               read_cgroup(cg + "/memory.current").c_str());
        printf("  pids.current   = %s\n",
               read_cgroup(cg + "/pids.current").c_str());

        _exit(0);
    }

    // 将子进程放入 cgroup
    write_cgroup(cg + "/cgroup.procs", std::to_string(child));

    int status;
    waitpid(child, &status, 0);

    // 4. 检查 OOM 事件
    std::ifstream events(cg + "/memory.events");
    std::string line;
    printf("[5] memory.events:\n");
    while (std::getline(events, line)) {
        printf("  %s\n", line.c_str());
    }

    // 5. 清理
    rmdir(cg.c_str());
    printf("[6] Cleaned up cgroup ✓\n");

    return 0;
}
