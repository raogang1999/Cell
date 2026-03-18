// Unit 00 - 实验 1: fork + exec 基础
// 演示：父进程 fork 出子进程，子进程通过 exec 替换为新程序
//
// 编译运行：
//   g++ -std=c++20 -o fork_exec fork_exec.cpp && ./fork_exec

#include <cstdio>
#include <cstdlib>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

int main() {
    printf("=== fork + exec 演示 ===\n");
    printf("[父进程] 我的 PID = %d\n", getpid());

    pid_t child = fork();

    if (child < 0) {
        perror("fork 失败");
        return 1;
    }

    if (child == 0) {
        // ---- 子进程 ----
        printf("[子进程] 我的 PID = %d, 父进程 PID = %d\n", getpid(), getppid());
        printf("[子进程] 即将 exec 替换为 'echo hello from child'\n");

        // execl 会把当前进程替换为 /bin/echo
        // 如果 execl 成功，下面的 printf 永远不会执行
        execl("/bin/echo", "echo", "hello from child", nullptr);

        // 只有 exec 失败才会到这里
        perror("exec 失败");
        _exit(1);
    }

    // ---- 父进程 ----
    printf("[父进程] 创建了子进程 PID = %d, 等待它结束...\n", child);

    int status = 0;
    waitpid(child, &status, 0);

    if (WIFEXITED(status)) {
        printf("[父进程] 子进程正常退出, exit code = %d\n", WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        printf("[父进程] 子进程被信号杀死, signal = %d\n", WTERMSIG(status));
    }

    return 0;
}
