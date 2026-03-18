// Unit 00 - 实验 5: pipe 管道通信
// 演示：父子进程通过管道传递数据 —— 这是容器捕获 stdout/stderr 的基础
//
// 编译运行：
//   g++ -std=c++20 -o pipe_demo pipe_demo.cpp && ./pipe_demo

#include <cstdio>
#include <cstring>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

int main() {
    printf("=== pipe 管道通信演示 ===\n\n");

    // pipe() 创建一对文件描述符：pipe_fd[0] 读端, pipe_fd[1] 写端
    //
    //   父进程                    子进程
    //   读 pipe_fd[0] ◄────────── 写 pipe_fd[1]
    //
    int pipe_fd[2];
    if (pipe(pipe_fd) < 0) {
        perror("pipe 失败");
        return 1;
    }

    printf("管道已创建: 读端 fd=%d, 写端 fd=%d\n", pipe_fd[0], pipe_fd[1]);

    pid_t child = fork();
    if (child < 0) {
        perror("fork 失败");
        return 1;
    }

    if (child == 0) {
        // ---- 子进程：写入管道 ----
        close(pipe_fd[0]);  // 子进程不读，关闭读端

        // 把 stdout 重定向到管道写端
        // 这样子进程的 printf 会写入管道，而不是终端
        dup2(pipe_fd[1], STDOUT_FILENO);
        close(pipe_fd[1]);  // dup2 后原 fd 可以关闭

        // 现在 printf 的输出会进入管道
        printf("hello from child process!\n");
        printf("my PID is %d\n", getpid());
        printf("this output goes to the pipe, not the terminal\n");

        _exit(0);
    }

    // ---- 父进程：从管道读取 ----
    close(pipe_fd[1]);  // 父进程不写，关闭写端

    printf("\n父进程从管道读取子进程的 stdout:\n");
    printf("─────────────────────────────────\n");

    char buf[4096] = {};
    ssize_t total = 0;
    ssize_t n;
    while ((n = read(pipe_fd[0], buf + total, sizeof(buf) - total - 1)) > 0) {
        total += n;
    }
    buf[total] = '\0';

    printf("%s", buf);
    printf("─────────────────────────────────\n");
    printf("(共读取 %zd 字节)\n", total);

    close(pipe_fd[0]);

    int status = 0;
    waitpid(child, &status, 0);
    printf("\n子进程退出, code = %d\n", WEXITSTATUS(status));

    printf("\n=== 关键理解 ===\n");
    printf("  pipe + dup2 + fork 是 \"捕获子进程输出\" 的标准手法。\n");
    printf("  Cell 库的 CellExecutor 用同样的方法捕获容器内命令的 stdout/stderr。\n");
    printf("  dup2(pipe_fd, STDOUT_FILENO) 让子进程的 printf 写入管道而非终端。\n");

    return 0;
}
