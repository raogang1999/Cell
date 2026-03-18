/// @file seccomp_basics.cpp
/// @brief Unit 4 实验 1: 手动 seccomp — 禁止 getpid()
///
/// 编译: g++ -std=c++20 -o seccomp_basics seccomp_basics.cpp
/// 运行: ./seccomp_basics  (不需要 root)

#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

int main() {
    printf("=== Seccomp 基础实验 ===\n\n");

    // 1. 安装过滤器之前，getpid 正常工作
    printf("安装过滤器前: getpid() = %d\n", getpid());

    // 2. 构建 BPF 过滤器：禁止 SYS_getpid
    struct sock_filter filter[] = {
        // 加载架构
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
                 offsetof(struct seccomp_data, arch)),
        // 检查是否是 x86_64
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, AUDIT_ARCH_X86_64, 1, 0),
        // 不是 x86_64 → kill
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS),

        // 加载系统调用号
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
                 offsetof(struct seccomp_data, nr)),
        // 是 getpid? → 返回 ERRNO(EPERM)
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_getpid, 0, 1),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EPERM),

        // 其他 → 允许
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
    };

    struct sock_fprog prog = {
        .len = sizeof(filter) / sizeof(filter[0]),
        .filter = filter,
    };

    // 3. 必须先设置 NO_NEW_PRIVS
    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) < 0) {
        perror("prctl(NO_NEW_PRIVS)");
        return 1;
    }
    printf("✓ NO_NEW_PRIVS 已设置\n");

    // 4. 安装过滤器
    if (prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &prog, 0, 0) < 0) {
        perror("prctl(SECCOMP)");
        return 1;
    }
    printf("✓ Seccomp filter 已安装 (%zu 条指令)\n\n",
           sizeof(filter) / sizeof(filter[0]));

    // 5. 再次调用 getpid → 被拦截！
    long ret = syscall(SYS_getpid);
    if (ret < 0) {
        printf("安装过滤器后: getpid() 被拦截! errno=%d (%s)\n",
               errno, strerror(errno));
    } else {
        printf("安装过滤器后: getpid() = %ld (未被拦截?)\n", ret);
    }

    // 6. write 仍然正常
    printf("\n✓ write() 仍然正常工作（你看到这行就证明了）\n");

    return 0;
}
