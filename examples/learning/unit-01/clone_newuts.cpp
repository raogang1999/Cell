// examples/learning/unit-01/clone_newuts.cpp
// 实验 2：CLONE_NEWUTS 隔离 hostname
// 编译：cmake .. && make u01_clone_newuts
// 运行：sudo ./examples/learning/unit-01/u01_clone_newuts

#include <cstdio>
#include <cstring>
#include <sched.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

static int child_func(void*) {
    const char* new_name = "my-container";
    if (sethostname(new_name, strlen(new_name)) < 0) {
        perror("sethostname");
        return 1;
    }

    char buf[256];
    gethostname(buf, sizeof(buf));
    printf("[child] hostname = %s\n", buf);
    return 0;
}

int main() {
    char host_before[256];
    gethostname(host_before, sizeof(host_before));
    printf("[parent] hostname before = %s\n", host_before);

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

    pid_t child = clone(child_func, stack_top,
                        CLONE_NEWUTS | SIGCHLD, nullptr);
    if (child < 0) {
        perror("clone");
        return 1;
    }

    int status;
    waitpid(child, &status, 0);

    char host_after[256];
    gethostname(host_after, sizeof(host_after));
    printf("[parent] hostname after = %s\n", host_after);
    printf("[parent] hostname changed? %s\n",
           strcmp(host_before, host_after) == 0 ? "NO ✓" : "YES ✗");

    munmap(stack, STACK_SIZE);
    return 0;
}
