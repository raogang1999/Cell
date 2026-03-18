// examples/learning/unit-03/memory_limit.cpp
// 实验 bonus：内存限制 + OOM kill 演示
// 编译：cmake .. && make u03_memory_limit
// 运行：sudo ./examples/learning/unit-03/u03_memory_limit

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sched.h>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

void write_cgroup(const std::string& path, const std::string& value) {
    std::ofstream f(path);
    if (f) f << value;
}

std::string read_cgroup(const std::string& path) {
    std::ifstream f(path);
    std::string val;
    std::getline(f, val);
    return val;
}

int main() {
    const std::string cg = "/sys/fs/cgroup/cell_memlimit";

    printf("=== 内存限制 + OOM Kill 演示 ===\n\n");

    // 创建 cgroup
    mkdir(cg.c_str(), 0755);

    // 限制 10MB 内存
    write_cgroup(cg + "/memory.max", "10485760");
    printf("[1] memory.max = 10MB\n");

    // fork 子进程
    pid_t child = fork();
    if (child == 0) {
        // 子进程：尝试分配 20MB 内存
        printf("[child] PID=%d, attempting to allocate 20MB...\n", getpid());
        fflush(stdout);

        // 逐步分配，每次 1MB
        for (int i = 0; i < 20; i++) {
            void* p = malloc(1024 * 1024); // 1MB
            if (!p) {
                printf("[child] malloc failed at %dMB\n", i);
                _exit(1);
            }
            // 必须实际写入，否则内核不分配物理页
            memset(p, 'A', 1024 * 1024);
            printf("[child] allocated %dMB\n", i + 1);
            fflush(stdout);
        }

        printf("[child] somehow survived?!\n");
        _exit(0);
    }

    // 将子进程放入 cgroup
    write_cgroup(cg + "/cgroup.procs", std::to_string(child));

    // 等待子进程
    int status;
    waitpid(child, &status, 0);

    // 检查结果
    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL) {
        printf("\n[parent] Child was KILLED (signal %d)\n", WTERMSIG(status));

        // 检查 OOM
        std::ifstream events(cg + "/memory.events");
        std::string line;
        while (std::getline(events, line)) {
            if (line.find("oom_kill") != std::string::npos) {
                printf("[parent] %s ← OOM Kill detected! ✓\n", line.c_str());
            }
        }
    } else if (WIFEXITED(status)) {
        printf("[parent] Child exited with code %d\n", WEXITSTATUS(status));
    }

    // 清理
    rmdir(cg.c_str());
    printf("[parent] cgroup cleaned up ✓\n");

    return 0;
}
