// examples/learning/unit-01/clone_combined.cpp
// 实验 3：PID + UTS + Mount namespace 组合隔离
// 编译：cmake .. && make u01_clone_combined
// 运行：sudo ./examples/learning/unit-01/u01_clone_combined

#include <cstdio>
#include <cstring>
#include <sched.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/wait.h>
#include <unistd.h>

static int child_func(void*) {
    sethostname("cell-demo", 9);

    // 重新挂载 /proc（需要 CLONE_NEWNS）
    umount2("/proc", MNT_DETACH);
    mount("proc", "/proc", "proc", 0, nullptr);

    char hostname[256];
    gethostname(hostname, sizeof(hostname));

    printf("=== Inside Container ===\n");
    printf("PID      = %d (should be 1)\n", getpid());
    printf("Hostname = %s\n", hostname);
    printf("Process list:\n");
    fflush(stdout);

    char* const args[] = {const_cast<char*>("ps"),
                          const_cast<char*>("aux"), nullptr};
    execvp("ps", args);
    perror("execvp");
    return 1;
}

int main() {
    printf("=== Host ===\n");
    printf("PID = %d\n\n", getpid());

    const size_t STACK_SIZE = 1024 * 1024;
    void* stack = mmap(nullptr, STACK_SIZE,
                       PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK,
                       -1, 0);
    if (stack == MAP_FAILED) {
        perror("mmap");
        return 1;
    }
    void* stack_top = static_cast<char*>(stack) + STACK_SIZE;

    int flags = CLONE_NEWPID | CLONE_NEWUTS | CLONE_NEWNS | SIGCHLD;

    pid_t child = clone(child_func, stack_top, flags, nullptr);
    if (child < 0) {
        perror("clone");
        return 1;
    }

    int status;
    waitpid(child, &status, 0);

    printf("\n=== Back to Host ===\n");
    printf("Container exited with code %d\n", WEXITSTATUS(status));

    munmap(stack, STACK_SIZE);
    return 0;
}
