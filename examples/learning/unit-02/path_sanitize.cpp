// examples/learning/unit-02/path_sanitize.cpp
// 实验 3：路径清理演示 — 防御路径穿越攻击
// 编译：cmake .. && make u02_path_sanitize
// 运行：./examples/learning/unit-02/u02_path_sanitize（不需要 root）

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

std::string sanitize_path(const std::string& path) {
    std::string resolved;
    try {
        resolved = fs::weakly_canonical(path).string();
    } catch (const fs::filesystem_error&) {
        // 无权限访问时（如非 root 访问 /proc/1/root），直接检查原始路径
        resolved = path;
    }

    static const std::vector<std::string> forbidden = {
        "/proc", "/sys/fs/cgroup", "/sys/kernel"
    };

    for (const auto& prefix : forbidden) {
        if (resolved.starts_with(prefix)) {
            return "[BLOCKED: " + resolved + "]";
        }
    }

    return resolved;
}

int main() {
    struct TestCase {
        const char* input;
        const char* description;
    };

    TestCase cases[] = {
        {"/home/rao/project",           "正常路径"},
        {"/home/rao/../rao/project",    "含 .. 的路径"},
        {"../../etc/shadow",            "路径穿越尝试"},
        {"/proc/1/root/etc/hosts",      "通过 /proc 访问"},
        {"/sys/fs/cgroup/memory",       "cgroup 路径"},
        {"/tmp/safe_dir",               "安全路径"},
        {"/sys/kernel/security",        "内核安全参数"},
    };

    printf("%-40s → %s\n", "输入路径", "清理结果");
    printf("%-40s   %s\n",
           "────────────────────────────────────────",
           "────────────────────────");

    for (const auto& tc : cases) {
        std::string result = sanitize_path(tc.input);
        printf("%-40s → %s  (%s)\n", tc.input, result.c_str(),
               tc.description);
    }

    return 0;
}
