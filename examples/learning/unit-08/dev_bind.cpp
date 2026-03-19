// dev_bind.cpp — User Namespace 内的设备节点处理
// 编译: g++ -o dev_bind dev_bind.cpp
// 运行: ./dev_bind    (不需要 sudo!)

#define _GNU_SOURCE
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

static int child_func(void* arg) {
    int* sync_pipe = static_cast<int*>(arg);
    char ch;
    if (read(sync_pipe[0], &ch, 1) < 0) { perror("read"); }
    close(sync_pipe[0]);

    printf("[child] uid=%d, 尝试 mknod...\n", getuid());

    // 尝试 mknod — 会失败！
    if (mknod("/tmp/test_null", S_IFCHR | 0666, makedev(1, 3)) != 0) {
        printf("[child] mknod 失败: %s (预期行为!)\n", strerror(errno));
    } else {
        printf("[child] mknod 成功 (意外!)\n");
        unlink("/tmp/test_null");
    }

    // 替代方案: bind mount 宿主的 /dev/null
    // 先创建一个空文件作为 mount point
    int fd = open("/tmp/test_null", O_CREAT | O_WRONLY, 0666);
    if (fd >= 0) close(fd);

    if (mount("/dev/null", "/tmp/test_null", NULL, MS_BIND, NULL) == 0) {
        printf("[child] bind mount /dev/null 成功!\n");

        // 验证可用性
        fd = open("/tmp/test_null", O_WRONLY);
        if (fd >= 0) {
            ssize_t n = write(fd, "test", 4);  // 写入 /dev/null
            (void)n;
            printf("[child] 写入 /dev/null 替身成功 (数据被丢弃)\n");
            close(fd);
        }

        umount("/tmp/test_null");
    } else {
        printf("[child] bind mount 失败: %s\n", strerror(errno));
    }

    unlink("/tmp/test_null");
    return 0;
}

static void write_file(const char* path, const char* data) {
    int fd = open(path, O_WRONLY);
    if (fd < 0) return;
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

    pid_t child = clone(child_func, static_cast<char*>(stack) + STACK_SIZE,
                        CLONE_NEWUSER | CLONE_NEWNS | SIGCHLD,
                        sync_pipe);
    if (child < 0) { perror("clone"); return 1; }
    close(sync_pipe[0]);

    char path[64], map[32];
    snprintf(path, sizeof(path), "/proc/%d/setgroups", child);
    write_file(path, "deny");
    snprintf(path, sizeof(path), "/proc/%d/uid_map", child);
    snprintf(map, sizeof(map), "0 %d 1", getuid());
    write_file(path, map);
    snprintf(path, sizeof(path), "/proc/%d/gid_map", child);
    snprintf(map, sizeof(map), "0 %d 1", getgid());
    write_file(path, map);

    ssize_t n = write(sync_pipe[1], "G", 1);
    (void)n;
    close(sync_pipe[1]);

    int status;
    waitpid(child, &status, 0);
    munmap(stack, STACK_SIZE);
    return 0;
}
