// Unit 00 - 实验 2: waitpid 与退出状态
// 演示：父进程如何获取子进程的退出状态、区分正常退出和被信号杀死
//
// 编译运行：
//   g++ -std=c++20 -o waitpid_demo waitpid_demo.cpp && ./waitpid_demo

#include <cstdio>
#include <cstdlib>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

// 辅助函数：fork 一个子进程，执行 action，然后在父进程等待并报告
void fork_and_wait(const char* desc, void (*action)()) {
    printf("\n--- %s ---\n", desc);

    pid_t child = fork();
    if (child == 0) {
        action();
        _exit(0); // 默认正常退出
    }

    int status = 0;
    waitpid(child, &status, 0);

    if (WIFEXITED(status)) {
        printf("  结果: 正常退出, code = %d\n", WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        printf("  结果: 被信号杀死, signal = %d (%s)\n",
               WTERMSIG(status),
               WTERMSIG(status) == SIGKILL ? "SIGKILL" :
               WTERMSIG(status) == SIGSEGV ? "SIGSEGV" :
               WTERMSIG(status) == SIGABRT ? "SIGABRT" : "OTHER");
    }
}

int main() {
    printf("=== waitpid 与退出状态演示 ===\n");
    printf("父进程 PID = %d\n", getpid());

    // 场景 1: 正常退出 (exit code 0)
    fork_and_wait("场景 1: 正常退出", []() {
        printf("  子进程: 我要正常退出了\n");
        _exit(0);
    });

    // 场景 2: 非零退出码
    fork_and_wait("场景 2: exit(42)", []() {
        printf("  子进程: 我要以 code=42 退出\n");
        _exit(42);
    });

    // 场景 3: 子进程自杀 (SIGKILL)
    fork_and_wait("场景 3: 被 SIGKILL 杀死", []() {
        printf("  子进程: 我要自杀了 (SIGKILL)\n");
        kill(getpid(), SIGKILL);
    });

    // 场景 4: 子进程触发段错误
    fork_and_wait("场景 4: 段错误 (SIGSEGV)", []() {
        printf("  子进程: 我要制造一个段错误\n");
        volatile int* p = nullptr;
        *p = 42; // SIGSEGV
    });

    printf("\n=== 演示结束 ===\n");
    return 0;
}
