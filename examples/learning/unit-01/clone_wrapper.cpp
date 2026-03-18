// examples/learning/unit-01/clone_wrapper.cpp
// 实验 4：用 std::function 封装 clone（模仿 Cell 库设计）
// 编译：cmake .. && make u01_clone_wrapper
// 运行：sudo ./examples/learning/unit-01/u01_clone_wrapper

#include <cstdio>
#include <cstring>
#include <functional>
#include <sched.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

struct CloneArg {
    std::function<int()>* func;
};

static int clone_entry(void* arg) {
    auto* ca = static_cast<CloneArg*>(arg);
    return (*ca->func)();
}

pid_t create_process(std::function<int()> func, int flags) {
    static constexpr size_t STACK_SIZE = 1024 * 1024;

    void* stack = mmap(nullptr, STACK_SIZE,
                       PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK,
                       -1, 0);
    if (stack == MAP_FAILED) {
        perror("mmap");
        return -1;
    }

    void* stack_top = static_cast<char*>(stack) + STACK_SIZE;
    CloneArg arg{&func};

    pid_t child = clone(clone_entry, stack_top, flags | SIGCHLD, &arg);
    if (child < 0) {
        perror("clone");
        munmap(stack, STACK_SIZE);
        return -1;
    }

    return child;
}

int main() {
    printf("[parent] PID=%d\n", getpid());

    int secret = 42;

    pid_t child = create_process([&secret]() -> int {
        printf("[child]  PID=%d, secret=%d\n", getpid(), secret);

        char hostname[256];
        gethostname(hostname, sizeof(hostname));

        sethostname("lambda-cell", 11);

        char new_hostname[256];
        gethostname(new_hostname, sizeof(new_hostname));
        printf("[child]  hostname: %s → %s\n", hostname, new_hostname);

        return 0;
    }, CLONE_NEWPID | CLONE_NEWUTS);

    if (child < 0) return 1;

    int status;
    waitpid(child, &status, 0);
    printf("[parent] child exited with code %d\n", WEXITSTATUS(status));

    return 0;
}
