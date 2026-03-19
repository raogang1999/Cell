// rootless_ns.cpp — 普通用户创建 PID + Mount 隔离容器
// 编译: g++ -o rootless_ns rootless_ns.cpp
// 运行: ./rootless_ns    (不需要 sudo!)

#define _GNU_SOURCE
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <unistd.h>
#include <fcntl.h>

static int child_func(void* arg) {
    int* sync_pipe = static_cast<int*>(arg);

    // 等待 uid_map 写入
    char ch;
    if (read(sync_pipe[0], &ch, 1) < 0) { perror("read"); }
    close(sync_pipe[0]);

    printf("[child] uid=%d, pid=%d\n", getuid(), getpid());

    // 重新挂载 /proc（PID namespace 需要）
    if (mount("proc", "/proc", "proc", 0, NULL) == 0) {
        printf("[child] /proc remounted for new PID namespace\n");

        // 读取 /proc/self/status 验证
        FILE* f = fopen("/proc/self/status", "r");
        if (f) {
            char line[256];
            while (fgets(line, sizeof(line), f)) {
                if (strncmp(line, "Pid:", 4) == 0 ||
                    strncmp(line, "NSpid:", 6) == 0 ||
                    strncmp(line, "Uid:", 4) == 0) {
                    printf("[child] %s", line);
                }
            }
            fclose(f);
        }

        // 恢复原 /proc
        umount2("/proc", MNT_DETACH);
        mount("proc", "/proc", "proc", 0, NULL);
    } else {
        perror("[child] mount /proc failed");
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
    printf("[parent] uid=%d\n", getuid());

    int sync_pipe[2];
    pipe(sync_pipe);

    const size_t STACK_SIZE = 1024 * 1024;
    void* stack = mmap(NULL, STACK_SIZE, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK, -1, 0);

    // CLONE_NEWUSER 必须与其他 NS 标志一起传入
    pid_t child = clone(child_func, static_cast<char*>(stack) + STACK_SIZE,
                        CLONE_NEWUSER | CLONE_NEWPID | CLONE_NEWNS | SIGCHLD,
                        sync_pipe);
    if (child < 0) {
        perror("clone failed");
        return 1;
    }
    close(sync_pipe[0]);

    // 写 uid/gid 映射
    char path[64], map[32];

    snprintf(path, sizeof(path), "/proc/%d/setgroups", child);
    write_file(path, "deny");

    snprintf(path, sizeof(path), "/proc/%d/uid_map", child);
    snprintf(map, sizeof(map), "0 %d 1", getuid());
    write_file(path, map);

    snprintf(path, sizeof(path), "/proc/%d/gid_map", child);
    snprintf(map, sizeof(map), "0 %d 1", getgid());
    write_file(path, map);

    // 通知子进程
    ssize_t n = write(sync_pipe[1], "G", 1);
    (void)n;
    close(sync_pipe[1]);

    int status;
    waitpid(child, &status, 0);
    printf("[parent] child exited (code=%d)\n", WEXITSTATUS(status));

    munmap(stack, STACK_SIZE);
    return 0;
}
