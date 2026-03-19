#include <cell/cell.hpp>
#include <cell/errors.hpp>

#include "cell_pool.hpp"
#include "cgroup_manager.hpp"
#include "cell_executor.hpp"
#include "cell_state.hpp"
#include "log.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <shared_mutex>
#include <sstream>
#include <unistd.h>
#include <unordered_map>

namespace cell {

// ---- Pimpl 实现 ----

struct CellManager::Impl {
    Options opts;
    std::unordered_map<std::string, detail::Cell> cells;
    mutable std::shared_mutex cells_mutex; // §9: 读多写少
    std::atomic<uint64_t> id_counter{0};   // §9: relaxed 递增
    std::unique_ptr<detail::CgroupManager> cgroup_mgr;
    std::unique_ptr<detail::CellPool> pool;

    explicit Impl(Options opts) : opts(std::move(opts)) {
        // 如果配置了 cgroup_root，初始化 CgroupManager
        if (!this->opts.cgroup_root.empty()) {
            std::string root = this->opts.cgroup_root;

            // 检查 cgroup root 是否可写
            if (!is_cgroup_writable(root)) {
                // 默认路径不可写，尝试用户委托的 cgroup 子树
                CELL_LOG_WARN("cgroup root '%s' not writable, "
                              "trying user cgroup", root.c_str());
                root = detail::CgroupManager::detect_user_cgroup_root();
                if (root.empty()) {
                    CELL_LOG_WARN("cgroup disabled: no writable cgroup root");
                } else {
                    this->opts.cgroup_root = root;
                }
            }

            if (!root.empty()) {
                cgroup_mgr = std::make_unique<detail::CgroupManager>(
                    root, this->opts.detect_cgroup_version);
                cleanup_orphans();
            }
        }
    }

    /// 检查 cgroup 根目录是否可写
    static bool is_cgroup_writable(const std::string& root) {
        namespace fs = std::filesystem;
        std::error_code ec;
        fs::create_directories(root, ec);
        if (ec && !fs::exists(root, ec)) return false;

        std::string test = root + "/.cell_write_test";
        std::ofstream f(test);
        if (!f) return false;
        f.close();
        fs::remove(test, ec);
        return true;
    }

    /// 扫描 cgroup_root 下的残留目录，清理孤儿进程和 cgroup
    void cleanup_orphans() {
        namespace fs = std::filesystem;
        std::error_code ec;
        if (!fs::exists(opts.cgroup_root, ec) ||
            !fs::is_directory(opts.cgroup_root, ec)) {
            return;
        }

        int cleaned = 0;
        for (const auto& entry : fs::directory_iterator(opts.cgroup_root, ec)) {
            if (!entry.is_directory()) continue;

            std::string dir_name = entry.path().filename().string();
            // 跳过 cgroup 控制文件
            if (dir_name.starts_with("cgroup.")) continue;

            // 检查 cgroup.procs 是否有残留进程
            std::string procs_path = entry.path().string() + "/cgroup.procs";
            std::ifstream procs(procs_path);
            bool has_procs = false;
            if (procs) {
                std::string line;
                while (std::getline(procs, line)) {
                    if (!line.empty()) {
                        has_procs = true;
                        try {
                            pid_t pid = std::stoi(line);
                            if (pid > 0) {
                                kill(pid, SIGKILL);
                            }
                        } catch (...) {}
                    }
                }
                procs.close();
            }

            if (has_procs) {
                usleep(50000); // 50ms 等待进程退出
            }

            // 删除 cgroup 目录
            if (rmdir(entry.path().c_str()) == 0) {
                ++cleaned;
                CELL_LOG_INFO("orphan cleanup: removed %s",
                              entry.path().c_str());
            }
        }

        if (cleaned > 0) {
            CELL_LOG_INFO("orphan cleanup: found %d stale cgroup dirs, "
                          "cleaned %d", cleaned, cleaned);
        }
    }

    std::string generate_id() {
        uint64_t seq = id_counter.fetch_add(1, std::memory_order_relaxed);
        std::ostringstream ss;
        ss << std::hex << std::setw(8) << std::setfill('0') << seq;
        return ss.str();
    }
};

// ---- CellManager 构造/析构/移动 ----

CellManager::CellManager() : CellManager(Options{}) {}

CellManager::CellManager(Options opts)
    : impl_(std::make_unique<Impl>(std::move(opts))) {
    // 初始化对象池（如果配置了 pool_size）
    if (impl_->opts.pool_size > 0) {
        CellConfig default_config;
        impl_->pool = std::make_unique<detail::CellPool>(
            impl_->opts.pool_size, default_config);
        // 预填充池
        for (size_t i = 0; i < impl_->opts.pool_size; ++i) {
            impl_->pool->release(impl_->generate_id());
        }
    }

    CELL_LOG_INFO("CellManager created, rootfs='%s', pool_size=%zu, cgroup='%s'",
                  impl_->opts.rootfs_path.c_str(), impl_->opts.pool_size,
                  impl_->opts.cgroup_root.c_str());
}

CellManager::~CellManager() {
    if (impl_) {
        destroy_all();
    }
}

CellManager::CellManager(CellManager&&) noexcept = default;
CellManager& CellManager::operator=(CellManager&&) noexcept = default;

// ---- 公开接口 ----

std::string CellManager::create(const CellConfig& config) {
    // 尝试从池中获取
    std::string id;
    if (impl_->pool) {
        id = impl_->pool->acquire();
    }
    if (id.empty()) {
        id = impl_->generate_id();
    }

    CELL_LOG_INFO("creating cell id=%s, isolation=%d", id.c_str(),
                  static_cast<int>(config.get_isolation()));

    detail::Cell cell(id, config);

    // cgroup 预创建：在 create 阶段一次性完成 mkdir + set_limits
    // exec 时仅需 reset + attach，省去反复 create/destroy 的开销
    if (impl_->cgroup_mgr) {
        const auto& limits = config.get_resources();
        if (limits.memory_bytes > 0 || limits.max_pids > 0 ||
            limits.cpu_percent > 0) {
            impl_->cgroup_mgr->backend().create(id);
            impl_->cgroup_mgr->backend().set_limits(id, limits);
        }
    }

    {
        std::unique_lock lock(impl_->cells_mutex);
        impl_->cells.emplace(id, std::move(cell));
    }

    return id;
}

ExecResult CellManager::exec(const std::string& cell_id,
                             const std::string& command,
                             const std::vector<std::string>& args,
                             std::chrono::milliseconds timeout) {
    // 查找容器（读锁）
    {
        std::shared_lock lock(impl_->cells_mutex);
        auto it = impl_->cells.find(cell_id);
        if (it == impl_->cells.end()) {
            throw CellNotFoundError(cell_id);
        }
    }

    // 更新状态为 Running（写锁）
    {
        std::unique_lock lock(impl_->cells_mutex);
        auto it = impl_->cells.find(cell_id);
        if (it != impl_->cells.end()) {
            it->second.transition_to(CellState::Running);
        }
    }

    // 执行（不持锁，exec 可能耗时）
    const CellConfig* config_ptr = nullptr;
    {
        std::shared_lock lock(impl_->cells_mutex);
        auto it = impl_->cells.find(cell_id);
        if (it != impl_->cells.end()) {
            config_ptr = &it->second.config();
        }
    }

    if (!config_ptr) {
        throw CellNotFoundError(cell_id);
    }

    ExecResult result = detail::CellExecutor::run(
        cell_id, *config_ptr, impl_->opts.rootfs_path, command, args, timeout,
        impl_->cgroup_mgr ? &impl_->cgroup_mgr->backend() : nullptr,
        impl_->cgroup_mgr != nullptr /* reuse_cgroup: cgroup 已在 create 时预创建 */);

    // 更新状态为 Exited
    {
        std::unique_lock lock(impl_->cells_mutex);
        auto it = impl_->cells.find(cell_id);
        if (it != impl_->cells.end()) {
            it->second.transition_to(CellState::Exited);
        }
    }

    return result;
}

void CellManager::freeze(const std::string& cell_id) {
    std::unique_lock lock(impl_->cells_mutex);
    auto it = impl_->cells.find(cell_id);
    if (it == impl_->cells.end()) {
        throw CellNotFoundError(cell_id);
    }
    it->second.transition_to(CellState::Frozen);
    if (impl_->cgroup_mgr) {
        impl_->cgroup_mgr->backend().freeze(cell_id);
    }
}

void CellManager::unfreeze(const std::string& cell_id) {
    std::unique_lock lock(impl_->cells_mutex);
    auto it = impl_->cells.find(cell_id);
    if (it == impl_->cells.end()) {
        throw CellNotFoundError(cell_id);
    }
    it->second.transition_to(CellState::Running);
    if (impl_->cgroup_mgr) {
        impl_->cgroup_mgr->backend().unfreeze(cell_id);
    }
}

void CellManager::destroy(const std::string& cell_id) {
    std::unique_lock lock(impl_->cells_mutex);
    auto it = impl_->cells.find(cell_id);
    if (it == impl_->cells.end()) {
        return; // idempotent
    }

    CELL_LOG_INFO("destroying cell %s", cell_id.c_str());
    auto& cell = it->second;

    // 如果有运行中的进程，kill 它
    if (cell.pid() > 0 && cell.state() == CellState::Running) {
        kill(cell.pid(), SIGKILL);
    }

    // cgroup 在 create 时预创建，destroy 时统一清理
    if (impl_->cgroup_mgr) {
        try {
            impl_->cgroup_mgr->backend().destroy(cell_id);
        } catch (...) {
            CELL_LOG_WARN("cgroup cleanup failed for %s", cell_id.c_str());
        }
    }

    it->second.transition_to(CellState::Destroyed);
    std::string destroyed_id = it->first;
    impl_->cells.erase(it);

    // 归还 ID 到池
    if (impl_->pool) {
        impl_->pool->release(destroyed_id);
    }
}

void CellManager::destroy_all() {
    std::unique_lock lock(impl_->cells_mutex);
    CELL_LOG_INFO("destroying all cells (%zu)", impl_->cells.size());

    for (auto& [id, cell] : impl_->cells) {
        if (cell.pid() > 0 && cell.state() == CellState::Running) {
            kill(cell.pid(), SIGKILL);
        }
        // 清理预创建的 cgroup
        if (impl_->cgroup_mgr) {
            try {
                impl_->cgroup_mgr->backend().destroy(id);
            } catch (...) {}
        }
    }
    impl_->cells.clear();
}

CellHandle CellManager::get_handle(const std::string& cell_id) const {
    std::shared_lock lock(impl_->cells_mutex);
    auto it = impl_->cells.find(cell_id);
    if (it == impl_->cells.end()) {
        throw CellNotFoundError(cell_id);
    }
    return it->second.to_handle();
}

std::vector<std::string> CellManager::list_active() const {
    std::shared_lock lock(impl_->cells_mutex);
    std::vector<std::string> ids;
    ids.reserve(impl_->cells.size());
    for (const auto& [id, _] : impl_->cells) {
        ids.push_back(id);
    }
    return ids;
}

} // namespace cell
