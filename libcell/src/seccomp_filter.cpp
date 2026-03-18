/// @file seccomp_filter.cpp
/// @brief Seccomp-BPF 过滤器实现
#include "seccomp_filter.hpp"
#include "log.hpp"

#include <cerrno>
#include <cstring>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

// BPF 辅助宏
#define BPF_LOAD_SYSCALL_NR \
    BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr))

#define BPF_LOAD_ARCH \
    BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, arch))

#define BPF_ALLOW BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW)
#define BPF_KILL  BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS)
#define BPF_DENY_ERRNO(e) BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | (e & 0xFFFF))

namespace cell::detail {

void SeccompFilter::apply(SeccompProfile profile) {
    if (profile == SeccompProfile::Disabled) {
        return;
    }

    auto filter = (profile == SeccompProfile::Permissive)
                      ? build_permissive()
                      : build_strict();

    load_filter(filter);
    CELL_LOG_INFO("seccomp %s filter applied (%zu instructions)",
                  profile == SeccompProfile::Permissive ? "permissive" : "strict",
                  filter.size());
}

size_t SeccompFilter::instruction_count(SeccompProfile profile) {
    if (profile == SeccompProfile::Disabled) return 0;
    auto filter = (profile == SeccompProfile::Permissive)
                      ? build_permissive()
                      : build_strict();
    return filter.size();
}

std::vector<struct sock_filter> SeccompFilter::build_permissive() {
    // 黑名单：这些系统调用在容器中被禁止
    static const int blocked_syscalls[] = {
        SYS_mount,
        SYS_umount2,
        SYS_reboot,
        SYS_swapon,
        SYS_swapoff,
        SYS_ptrace,
        SYS_kexec_load,
        SYS_init_module,
        SYS_delete_module,
        SYS_pivot_root,
        SYS_sethostname,
        SYS_setdomainname,
#ifdef SYS_iopl
        SYS_iopl,
#endif
#ifdef SYS_ioperm
        SYS_ioperm,
#endif
        SYS_unshare,
    };

    std::vector<struct sock_filter> prog;

    // 1. 检查架构 — 必须是 x86_64
    prog.push_back(BPF_LOAD_ARCH);
    prog.push_back(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, AUDIT_ARCH_X86_64, 1, 0));
    prog.push_back(BPF_KILL); // 非 x86_64 直接 kill

    // 2. 加载系统调用号
    prog.push_back(BPF_LOAD_SYSCALL_NR);

    // 3. 对每个黑名单 syscall 生成跳转检查
    constexpr int n = sizeof(blocked_syscalls) / sizeof(blocked_syscalls[0]);
    for (int i = 0; i < n; ++i) {
        // 如果匹配 → 跳到 KILL（在最后）
        // jt = 到 KILL 的距离 = (n - 1 - i) + 1 条 = n - i
        // jf = 0, 继续检查下一个
        prog.push_back(
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K,
                     static_cast<__u32>(blocked_syscalls[i]),
                     static_cast<uint8_t>(n - i), 0));
    }

    // 4. 默认允许（不在黑名单中）
    prog.push_back(BPF_ALLOW);

    // 5. 黑名单匹配 → KILL
    prog.push_back(BPF_KILL);

    return prog;
}

std::vector<struct sock_filter> SeccompFilter::build_strict() {
    // 白名单：只有这些系统调用被允许
    static const int allowed_syscalls[] = {
        // 文件 I/O
        SYS_read, SYS_write, SYS_close, SYS_openat, SYS_fstat,
        SYS_lseek, SYS_pread64, SYS_pwrite64, SYS_readv, SYS_writev,
        SYS_access, SYS_dup, SYS_dup2,
#ifdef SYS_dup3
        SYS_dup3,
#endif
        SYS_fcntl, SYS_flock, SYS_fsync, SYS_fdatasync,
        SYS_truncate, SYS_ftruncate, SYS_getdents64,
        SYS_getcwd, SYS_chdir, SYS_fchdir,
        SYS_rename, SYS_mkdir, SYS_rmdir, SYS_link, SYS_unlink,
        SYS_symlink, SYS_readlink, SYS_chmod, SYS_fchmod,
        SYS_chown, SYS_fchown, SYS_lchown, SYS_umask,
        SYS_stat, SYS_lstat,
#ifdef SYS_statx
        SYS_statx,
#endif
        SYS_newfstatat,

        // 内存管理
        SYS_mmap, SYS_munmap, SYS_mprotect, SYS_brk,
        SYS_mremap, SYS_madvise, SYS_msync,

        // 进程
        SYS_exit, SYS_exit_group, SYS_wait4, SYS_waitid,
        SYS_clone, SYS_fork, SYS_vfork, SYS_execve,
        SYS_getpid, SYS_getppid, SYS_gettid,
        SYS_getuid, SYS_getgid, SYS_geteuid, SYS_getegid,
        SYS_getgroups, SYS_setpgid, SYS_getpgrp,
        SYS_setsid, SYS_getpgid, SYS_getsid,
        SYS_set_tid_address, SYS_set_robust_list,

        // 同步 & 时间
        SYS_futex, SYS_nanosleep, SYS_clock_nanosleep,
        SYS_clock_gettime, SYS_clock_getres, SYS_gettimeofday,
        SYS_times,

        // 信号
        SYS_rt_sigaction, SYS_rt_sigprocmask, SYS_rt_sigreturn,
        SYS_kill, SYS_tgkill, SYS_rt_sigpending, SYS_rt_sigsuspend,
        SYS_sigaltstack,

        // 网络（条件允许，容器可能需要）
        SYS_socket, SYS_connect, SYS_bind, SYS_listen,
        SYS_accept, SYS_accept4, SYS_sendto, SYS_recvfrom,
        SYS_sendmsg, SYS_recvmsg, SYS_shutdown,
        SYS_getsockname, SYS_getpeername,
        SYS_setsockopt, SYS_getsockopt,
        SYS_select, SYS_pselect6,

        // 管道 & epoll
        SYS_pipe, SYS_pipe2,
        SYS_epoll_create1, SYS_epoll_ctl, SYS_epoll_wait, SYS_epoll_pwait,
        SYS_poll, SYS_ppoll,
        SYS_eventfd2, SYS_timerfd_create, SYS_timerfd_settime,
        SYS_timerfd_gettime, SYS_signalfd4,

        // 杂项
        SYS_ioctl, SYS_getrandom, SYS_sysinfo, SYS_uname,
        SYS_prctl, SYS_arch_prctl,
        SYS_seccomp, // 允许安装子过滤器
        SYS_rseq,
#ifdef SYS_memfd_create
        SYS_memfd_create,
#endif
        SYS_prlimit64,
    };

    std::vector<struct sock_filter> prog;

    // 1. 检查架构
    prog.push_back(BPF_LOAD_ARCH);
    prog.push_back(BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, AUDIT_ARCH_X86_64, 1, 0));
    prog.push_back(BPF_KILL);

    // 2. 加载系统调用号
    prog.push_back(BPF_LOAD_SYSCALL_NR);

    // 3. 白名单检查：匹配则跳到 ALLOW
    constexpr int n = sizeof(allowed_syscalls) / sizeof(allowed_syscalls[0]);
    for (int i = 0; i < n; ++i) {
        // 匹配 → 跳到 ALLOW（在 KILL 之后的位置）
        // jt = 到 ALLOW 的距离 = (n - 1 - i) + 1 = n - i
        prog.push_back(
            BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K,
                     static_cast<__u32>(allowed_syscalls[i]),
                     static_cast<uint8_t>(n - i), 0));
    }

    // 4. 默认 KILL（不在白名单中）
    prog.push_back(BPF_KILL);

    // 5. 白名单匹配 → ALLOW
    prog.push_back(BPF_ALLOW);

    return prog;
}

void SeccompFilter::load_filter(const std::vector<struct sock_filter>& filter) {
    // 1. 设置 NO_NEW_PRIVS — seccomp 的前提条件
    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) < 0) {
        CELL_LOG_ERROR("prctl(NO_NEW_PRIVS) failed: %s", strerror(errno));
        return;
    }

    // 2. 构建 sock_fprog
    struct sock_fprog prog{};
    prog.len = static_cast<unsigned short>(filter.size());
    prog.filter = const_cast<struct sock_filter*>(filter.data());

    // 3. 安装过滤器
    if (prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &prog, 0, 0) < 0) {
        CELL_LOG_ERROR("prctl(SECCOMP_FILTER) failed: %s", strerror(errno));
        return;
    }
}

} // namespace cell::detail
