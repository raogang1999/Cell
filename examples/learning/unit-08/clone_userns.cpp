// clone_userns.cpp — 普通用户创建 User Namespace
// 编译: g++ -o clone_userns clone_userns.cpp
// 运行: ./clone_userns    (不需要 sudo!)

#define _GNU_SOURCE
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <unistd.h>
#include <fcntl.h>

static int child_func(void* arg) {
    int* sync_pipe = static_cast<int*>(arg);

    // 等待父进程写完 uid_map
    char ch;
    if (read(sync_pipe[0], &ch, 1) < 0) { perror("read"); }
    close(sync_pipe[0]);

    // 现在我们有映射了
    printf("子进程视角:\n");
    printf("  uid = %d\n", getuid());
    printf("  gid = %d\n", getgid());

    // 验证：在 User NS 内创建其他 namespace
    if (unshare(CLONE_NEWUTS) == 0) {
        printf("  unshare(CLONE_NEWUTS) 成功! (不需要 root)\n");
        sethostname("rootless-cell", 13);
        char hostname[64];
        gethostname(hostname, sizeof(hostname));
        printf("  hostname = %s\n", hostname);
    } else {
        perror("  unshare(CLONE_NEWUTS) 失败");
    }

    return 0;
}

static void write_file(const char* path, const char* data) {
    int fd = open(path, O_WRONLY);
    if (fd < 0) { perror(path); return; }
    ssize_t n = write(fd, data, strlen(data));
    (void)n;
    close(fd);
}

int main() {
    printf("父进程: uid=%d, gid=%d\n", getuid(), getgid());

    // 创建 sync pipe
    int sync_pipe[2];
    pipe(sync_pipe);

    // clone 只用 CLONE_NEWUSER — 不需要任何特权
    const size_t STACK_SIZE = 1024 * 1024;
    void* stack = mmap(NULL, STACK_SIZE, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK, -1, 0);
    void* stack_top = static_cast<char*>(stack) + STACK_SIZE;

    pid_t child = clone(child_func, stack_top,
                        CLONE_NEWUSER | SIGCHLD,
                        sync_pipe);
    if (child < 0) {
        perror("clone(CLONE_NEWUSER) 失败");
        return 1;
    }
    close(sync_pipe[0]);

    printf("父进程: 子进程 PID = %d\n", child);

    // 写 setgroups deny（安全要求）
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/setgroups", child);
    write_file(path, "deny");

    // 写 uid_map: 容器 0 → 宿主 uid
    snprintf(path, sizeof(path), "/proc/%d/uid_map", child);
    char map[32];
    snprintf(map, sizeof(map), "0 %d 1", getuid());
    write_file(path, map);

    // 写 gid_map: 容器 0 → 宿主 gid
    snprintf(path, sizeof(path), "/proc/%d/gid_map", child);
    snprintf(map, sizeof(map), "0 %d 1", getgid());
    write_file(path, map);

    // 通知子进程继续
    ssize_t n = write(sync_pipe[1], "G", 1);
    (void)n;
    close(sync_pipe[1]);

    // 等待子进程
    int status;
    waitpid(child, &status, 0);
    printf("父进程: 子进程退出 (code=%d)\n", WEXITSTATUS(status));

    munmap(stack, STACK_SIZE);
    return 0;
}
