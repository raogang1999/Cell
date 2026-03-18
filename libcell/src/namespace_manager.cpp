#include "namespace_manager.hpp"
#include "log.hpp"

#include <cerrno>
#include <cstring>
#include <sched.h>
#include <sys/mount.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cell/errors.hpp>

namespace cell::detail {

// clone() 要求的 C 风格入口函数
struct CloneArg {
    std::function<int()>* func;
};

static int clone_entry(void* arg) {
    auto* ca = static_cast<CloneArg*>(arg);
    return (*ca->func)();
}

pid_t NamespaceManager::create_isolated_process(
    std::function<int()> child_func, int clone_flags) {

    // 用 mmap 分配子进程栈（栈从高地址向低地址增长）
    void* stack = mmap(nullptr, STACK_SIZE, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK, -1, 0);
    if (stack == MAP_FAILED) {
        CELL_LOG_ERROR("mmap stack failed: %s", strerror(errno));
        throw CellCreateError("", "mmap stack failed: " +
                                      std::string(strerror(errno)));
    }

    // clone 需要栈顶指针（栈从高往低长）
    void* stack_top = static_cast<char*>(stack) + STACK_SIZE;

    CloneArg arg{&child_func};

    CELL_LOG_DEBUG("clone() with flags=0x%x", clone_flags);

    pid_t child = clone(clone_entry, stack_top, clone_flags, &arg);

    if (child < 0) {
        int err = errno;
        munmap(stack, STACK_SIZE);
        CELL_LOG_ERROR("clone() failed: %s", strerror(err));
        throw CellCreateError("", "clone() failed: " +
                                      std::string(strerror(err)));
    }

    CELL_LOG_INFO("created isolated process pid=%d", child);

    // 注意：这里不能立即 munmap stack，因为子进程还在用。
    // 子进程 exec 后栈会被替换。我们在 waitpid 后清理。
    // 但由于 clone 的栈在 exec 后就不再使用了，
    // 实际上在父进程 waitpid 回收子进程后可以安全释放。
    // 为简化，这里暂不释放（1MB，进程退出后内核回收）。
    // Phase 4 可以优化为 RAII guard。

    return child;
}

void NamespaceManager::set_hostname(const std::string& name) {
    if (sethostname(name.c_str(), name.size()) < 0) {
        CELL_LOG_ERROR("sethostname(%s) failed: %s", name.c_str(),
                       strerror(errno));
    } else {
        CELL_LOG_DEBUG("hostname set to '%s'", name.c_str());
    }
}

void NamespaceManager::remount_proc() {
    // 先 umount 旧的 /proc（可能继承自父进程的 mount namespace）
    umount2("/proc", MNT_DETACH);

    // 挂载新的 /proc，此时只显示当前 PID namespace 的进程
    if (mount("proc", "/proc", "proc", 0, nullptr) < 0) {
        CELL_LOG_ERROR("mount /proc failed: %s", strerror(errno));
    } else {
        CELL_LOG_DEBUG("remounted /proc for new PID namespace");
    }
}

} // namespace cell::detail
