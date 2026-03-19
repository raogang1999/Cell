// test_cell_lifecycle.cpp — 需要 sudo
// 端到端测试：create → exec → destroy

#include <cell/cell.hpp>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <unistd.h>

void test_exec_echo() {
    using namespace cell;

    CellManager mgr;
    auto config = CellConfig{}.isolation(IsolationLevel::Partial)
                     .rootless(RootlessMode::Auto);

    auto id = mgr.create(config);
    auto result = mgr.exec(id, "/bin/echo", {"hello", "from", "cell"});

    assert(result.success());
    assert(result.stdout_data.find("hello from cell") != std::string::npos);

    mgr.destroy(id);
    printf("[OK] exec echo\n");
}

void test_exec_hostname() {
    using namespace cell;

    CellManager mgr;
    auto config = CellConfig{}.isolation(IsolationLevel::Partial)
                     .rootless(RootlessMode::Auto);

    auto id = mgr.create(config);
    auto result = mgr.exec(id, "/bin/hostname", {});

    assert(result.success());
    // 应该以 "cell-" 开头
    assert(result.stdout_data.find("cell-") != std::string::npos);

    mgr.destroy(id);
    printf("[OK] exec hostname → %s", result.stdout_data.c_str());
}

void test_exec_ps() {
    using namespace cell;

    CellManager mgr;
    auto config = CellConfig{}.isolation(IsolationLevel::Partial)
                     .rootless(RootlessMode::Auto);

    auto id = mgr.create(config);
    auto result = mgr.exec(id, "/bin/ps", {"aux"});

    // ps 应该只看到很少的进程（PID namespace 隔离）
    printf("[OK] exec ps output:\n%s", result.stdout_data.c_str());

    mgr.destroy(id);
}

void test_exec_nonexistent() {
    using namespace cell;

    CellManager mgr;
    auto config = CellConfig{}.isolation(IsolationLevel::Partial)
                     .rootless(RootlessMode::Auto);

    auto id = mgr.create(config);
    auto result =
        mgr.exec(id, "/nonexistent/program", {},
                 std::chrono::seconds{5});

    assert(!result.success());
    assert(result.reason == ExitReason::ExecFailed);

    mgr.destroy(id);
    printf("[OK] exec nonexistent → ExecFailed\n");
}

void test_exec_timeout() {
    using namespace cell;

    CellManager mgr;
    auto config = CellConfig{}.isolation(IsolationLevel::Partial)
                     .rootless(RootlessMode::Auto);

    auto id = mgr.create(config);
    auto result =
        mgr.exec(id, "/bin/sleep", {"100"}, std::chrono::seconds{2});

    assert(!result.success());
    assert(result.timeout());

    mgr.destroy(id);
    printf("[OK] exec timeout → TimeoutKilled\n");
}

void test_exec_exit_code() {
    using namespace cell;

    CellManager mgr;
    auto config = CellConfig{}.isolation(IsolationLevel::Partial)
                     .rootless(RootlessMode::Auto);

    auto id = mgr.create(config);
    auto result = mgr.exec(id, "/bin/sh", {"-c", "exit 42"});

    assert(result.exit_code == 42);
    assert(result.reason == ExitReason::Normal);

    mgr.destroy(id);
    printf("[OK] exec exit code 42\n");
}

void test_exec_stderr() {
    using namespace cell;

    CellManager mgr;
    auto config = CellConfig{}.isolation(IsolationLevel::Partial)
                     .rootless(RootlessMode::Auto);

    auto id = mgr.create(config);
    auto result =
        mgr.exec(id, "/bin/sh", {"-c", "echo error_msg >&2"});

    assert(result.success());
    assert(result.stderr_data.find("error_msg") != std::string::npos);

    mgr.destroy(id);
    printf("[OK] exec stderr capture\n");
}

int main() {
    printf("=== Cell 容器生命周期测试 ===\n");
    if (geteuid() != 0) {
        printf("(rootless mode - 非 root 用户)\n");
    }
    printf("\n");

    test_exec_echo();
    test_exec_hostname();
    test_exec_ps();
    test_exec_nonexistent();
    test_exec_timeout();
    test_exec_exit_code();
    test_exec_stderr();

    printf("\n=== 全部通过 ===\n");
    return 0;
}
