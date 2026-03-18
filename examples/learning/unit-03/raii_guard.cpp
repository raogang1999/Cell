// examples/learning/unit-03/raii_guard.cpp
// 实验 3：RAII Guard 异常安全演示
// 编译：cmake .. && make u03_raii_guard
// 运行：./examples/learning/unit-03/u03_raii_guard（不需要 root）

#include <cstdio>
#include <stdexcept>
#include <string>

class ResourceGuard {
    std::string name_;
    bool released_ = false;

  public:
    explicit ResourceGuard(std::string name) : name_(std::move(name)) {
        printf("  [Guard] acquired: %s\n", name_.c_str());
    }

    ~ResourceGuard() {
        if (!released_) {
            printf("  [Guard] auto-released: %s ✓\n", name_.c_str());
        } else {
            printf("  [Guard] already released: %s (skipped)\n",
                   name_.c_str());
        }
    }

    ResourceGuard(const ResourceGuard&) = delete;
    ResourceGuard& operator=(const ResourceGuard&) = delete;

    void release() {
        released_ = true;
        printf("  [Guard] manually released: %s\n", name_.c_str());
    }
};

void normal_path() {
    printf("\n--- Normal path ---\n");
    ResourceGuard g("cgroup-001");
    printf("  doing work...\n");
}

void exception_path() {
    printf("\n--- Exception path ---\n");
    ResourceGuard g("cgroup-002");
    printf("  doing work...\n");
    throw std::runtime_error("something broke!");
}

void release_path() {
    printf("\n--- Release path ---\n");
    ResourceGuard g("cgroup-003");
    printf("  doing work...\n");
    g.release();
}

int main() {
    normal_path();

    try {
        exception_path();
    } catch (const std::exception& e) {
        printf("  caught: %s\n", e.what());
    }

    release_path();

    printf("\nAll guards cleaned up properly ✓\n");
    return 0;
}
