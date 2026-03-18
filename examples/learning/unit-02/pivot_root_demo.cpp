// examples/learning/unit-02/pivot_root_demo.cpp
// 实验 2：pivot_root 7 步切换根文件系统
// 编译：cmake .. && make u02_pivot_root
// 运行：sudo ./examples/learning/unit-02/u02_pivot_root
//
// 前提：需要准备 rootfs
//   mkdir -p /tmp/test_rootfs && cd /tmp/test_rootfs
//   docker export $(docker create alpine:3.19) | tar -x

#include <cstdio>
#include <cstring>
#include <sched.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

static const char* ROOTFS = "/tmp/test_rootfs";

static int child_func(void*) {
    // 步骤 1: bind mount rootfs 到自身（pivot_root 要求它是挂载点）
    if (mount(ROOTFS, ROOTFS, nullptr, MS_BIND | MS_REC, nullptr) < 0) {
        perror("1. bind mount rootfs");
        return 1;
    }
    printf("[1] bind mount rootfs to itself ✓\n");

    // 步骤 2: 创建旧根挂载点
    char old_root[256];
    snprintf(old_root, sizeof(old_root), "%s/.old_root", ROOTFS);
    mkdir(old_root, 0700);
    printf("[2] created .old_root ✓\n");

    // 步骤 3: pivot_root（系统调用，无 glibc 封装）
    if (syscall(SYS_pivot_root, ROOTFS, old_root) < 0) {
        perror("3. pivot_root");
        return 1;
    }
    printf("[3] pivot_root ✓\n");

    // 步骤 4: chdir("/")
    chdir("/");
    printf("[4] chdir(/) ✓\n");

    // 步骤 5: 挂载 /proc
    mkdir("/proc", 0555);
    mount("proc", "/proc", "proc", 0, nullptr);
    printf("[5] mount /proc ✓\n");

    // 步骤 6: 卸载旧根（MNT_DETACH 延迟卸载，安全）
    umount2("/.old_root", MNT_DETACH);
    printf("[6] umount .old_root ✓\n");

    // 步骤 7: 删除旧根挂载点
    rmdir("/.old_root");
    printf("[7] rmdir .old_root ✓\n");

    // === 验证隔离效果 ===
    printf("\n=== Inside Container ===\n");
    printf("PID = %d\n", getpid());
    printf("Root contents:\n");
    fflush(stdout);

    char* const args[] = {(char*)"ls", (char*)"/", nullptr};
    execvp("/bin/ls", args);
    perror("execvp ls");
    return 1;
}

int main() {
    if (access(ROOTFS, F_OK) != 0) {
        printf("ERROR: rootfs not found at %s\n", ROOTFS);
        printf("Please prepare it first:\n");
        printf("  mkdir -p %s && cd %s\n", ROOTFS, ROOTFS);
        printf("  docker export $(docker create alpine:3.19) | tar -x\n");
        return 1;
    }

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
    printf("\n[parent] container exited with code %d\n", WEXITSTATUS(status));

    munmap(stack, STACK_SIZE);
    return 0;
}
