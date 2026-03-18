// examples/learning/unit-02/bind_mount_demo.cpp
// 实验 1：bind mount 基础 — readonly 保护演示
// 编译：cmake .. && make u02_bind_mount
// 运行：sudo ./examples/learning/unit-02/u02_bind_mount

#include <cstdio>
#include <cstring>
#include <sched.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int child_func(void*) {
    mkdir("/tmp/container_view", 0755);

    // 将 /usr/bin bind mount 到 /tmp/container_view
    if (mount("/usr/bin", "/tmp/container_view", nullptr,
              MS_BIND | MS_REC, nullptr) < 0) {
        perror("bind mount");
        return 1;
    }

    printf("[child] bind mount /usr/bin -> /tmp/container_view\n");

    // 验证：能看到同样的文件
    printf("[child] ls /tmp/container_view/ls = ");
    if (access("/tmp/container_view/ls", F_OK) == 0) {
        printf("exists ✓\n");
    } else {
        printf("not found ✗\n");
    }

    // 只读 remount（需要先 bind 再 remount）
    mount(nullptr, "/tmp/container_view", nullptr,
          MS_BIND | MS_REC | MS_REMOUNT | MS_RDONLY, nullptr);

    // 尝试写入（应该失败）
    FILE* f = fopen("/tmp/container_view/test_write", "w");
    if (f) {
        printf("[child] write succeeded ✗ (should be readonly)\n");
        fclose(f);
    } else {
        printf("[child] write blocked ✓ (readonly mount)\n");
    }

    // 清理
    umount("/tmp/container_view");
    rmdir("/tmp/container_view");

    return 0;
}

int main() {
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
                        CLONE_NEWNS | SIGCHLD, nullptr);
    if (child < 0) {
        perror("clone");
        return 1;
    }

    int status;
    waitpid(child, &status, 0);

    printf("[parent] /tmp/container_view exists? %s\n",
           access("/tmp/container_view", F_OK) == 0
               ? "YES" : "NO ✓ (cleaned up)");

    munmap(stack, STACK_SIZE);
    return 0;
}
