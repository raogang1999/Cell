// examples/learning/unit-01/clone_newpid.cpp
// 实验 1：clone() 创建新 PID namespace
// 编译：cmake .. && make u01_clone_newpid
// 运行：sudo ./examples/learning/unit-01/u01_clone_newpid

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sched.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

static int child_func(void* arg) {
    printf("[child] My PID  = %d\n", getpid());
    printf("[child] My PPID = %d\n", getppid());
    printf("[child] Secret message: %s\n", static_cast<char*>(arg));
    return 0;
}

int main() {
    printf("[parent] My PID = %d\n", getpid());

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

    const char* msg = "Hello from new PID namespace!";

    pid_t child_pid = clone(child_func, stack_top,
                            CLONE_NEWPID | SIGCHLD,
                            const_cast<char*>(msg));

    if (child_pid < 0) {
        perror("clone");
        return 1;
    }

    printf("[parent] Created child, host PID = %d\n", child_pid);

    int status;
    waitpid(child_pid, &status, 0);
    printf("[parent] Child exited with code %d\n", WEXITSTATUS(status));

    munmap(stack, STACK_SIZE);
    return 0;
}
