// test_cell_config.cpp — 纯用户态测试，不需要 root
// 验证 CellConfig Builder + ExecResult + 错误类型

#include <cell/cell.hpp>
#include <cassert>
#include <cstdio>
#include <stdexcept>

void test_config_builder() {
    using namespace cell;

    auto config = CellConfig{}
                      .isolation(IsolationLevel::Full)
                      .memory_mb(256)
                      .cpu(50)
                      .max_pids(64)
                      .mount("/tmp", "/workspace", false)
                      .working_dir("/workspace")
                      .env("PATH", "/usr/bin")
                      .seccomp(SeccompProfile::Strict)
                      .enable_network()
                      .use_overlay();

    assert(config.get_isolation() == IsolationLevel::Full);
    assert(config.get_resources().memory_bytes == 256ULL * 1024 * 1024);
    assert(config.get_resources().cpu_percent == 50);
    assert(config.get_resources().max_pids == 64);
    assert(config.get_mounts().size() == 1);
    assert(config.get_mounts()[0].host_path == "/tmp");
    assert(config.get_mounts()[0].container_path == "/workspace");
    assert(config.get_mounts()[0].readonly == false);
    assert(config.get_working_dir() == "/workspace");
    assert(config.get_env().size() == 1);
    assert(config.get_env()[0].first == "PATH");
    assert(config.get_seccomp() == SeccompProfile::Strict);
    assert(config.get_network() == true);
    assert(config.get_overlay() == true);

    // rootless builder
    auto rl_config = CellConfig{}.rootless(RootlessMode::Auto)
                         .uid_map(1000, 0, 1)
                         .gid_map(1000, 0, 1);
    assert(rl_config.get_rootless() == RootlessMode::Auto);
    assert(rl_config.get_uid_map().host_id == 1000);
    assert(rl_config.get_gid_map().host_id == 1000);

    printf("[OK] config builder\n");
}

void test_config_defaults() {
    using namespace cell;

    CellConfig config;
    assert(config.get_isolation() == IsolationLevel::Partial);
    assert(config.get_resources().memory_bytes == 0);
    assert(config.get_resources().cpu_percent == 0);
    assert(config.get_resources().max_pids == 0);
    assert(config.get_mounts().empty());
    assert(config.get_working_dir() == "/workspace");
    assert(config.get_env().empty());
    assert(config.get_seccomp() == SeccompProfile::Disabled);
    assert(config.get_network() == false);
    assert(config.get_overlay() == false);
    assert(config.get_rootless() == RootlessMode::ForceOff);
    assert(config.get_uid_map().range == 1);

    printf("[OK] config defaults\n");
}

void test_exec_result() {
    using namespace cell;

    ExecResult r;
    assert(!r.success());

    r.exit_code = 0;
    r.reason = ExitReason::Normal;
    assert(r.success());
    assert(!r.oom());
    assert(!r.timeout());

    r.reason = ExitReason::OOMKilled;
    assert(!r.success());
    assert(r.oom());

    r.reason = ExitReason::TimeoutKilled;
    assert(r.timeout());

    printf("[OK] exec result\n");
}

void test_error_types() {
    using namespace cell;

    try {
        throw CellCreateError("abc123", "clone failed");
    } catch (const CellError& e) {
        assert(std::string(e.what()).find("abc123") != std::string::npos);
    }

    try {
        throw CellNotFoundError("xyz789");
    } catch (const CellError& e) {
        assert(std::string(e.what()).find("xyz789") != std::string::npos);
    }

    try {
        throw CellStateError("abc", "Running", "Created");
    } catch (const CellError& e) {
        assert(std::string(e.what()).find("Running") != std::string::npos);
    }

    printf("[OK] error types\n");
}

void test_cell_manager_create_destroy() {
    using namespace cell;

    CellManager mgr;
    auto config = CellConfig{}.memory_mb(100).max_pids(32);

    auto id1 = mgr.create(config);
    auto id2 = mgr.create(config);

    assert(!id1.empty());
    assert(!id2.empty());
    assert(id1 != id2);

    auto active = mgr.list_active();
    assert(active.size() == 2);

    auto handle = mgr.get_handle(id1);
    assert(handle.id == id1);
    assert(handle.state == CellState::Created);

    mgr.destroy(id1);
    active = mgr.list_active();
    assert(active.size() == 1);

    // destroy 不存在的 id 应该不抛异常（幂等）
    mgr.destroy("nonexistent");

    // get_handle 不存在的 id 应该抛异常
    try {
        mgr.get_handle(id1);
        assert(false && "should have thrown");
    } catch (const CellNotFoundError&) {
        // expected
    }

    mgr.destroy_all();
    assert(mgr.list_active().empty());

    printf("[OK] cell manager create/destroy\n");
}

int main() {
    printf("=== Cell 用户态测试 (不需要 root) ===\n\n");

    test_config_builder();
    test_config_defaults();
    test_exec_result();
    test_error_types();
    test_cell_manager_create_destroy();

    printf("\n=== 全部通过 ===\n");
    return 0;
}
