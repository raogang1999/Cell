#include <cell/cell.hpp>
#include <cell/errors.hpp>

#include "cgroup_manager.hpp"
#include "cell_executor.hpp"
#include "cell_state.hpp"
#include "log.hpp"

#include <atomic>
#include <chrono>
#include <csignal>
#include <iomanip>
#include <mutex>
#include <shared_mutex>
#include <sstream>
#include <unordered_map>

namespace cell {

// ---- Pimpl 实现 ----

struct CellManager::Impl {
    Options opts;
    std::unordered_map<std::string, detail::Cell> cells;
    mutable std::shared_mutex cells_mutex; // §9: 读多写少
    std::atomic<uint64_t> id_counter{0};   // §9: relaxed 递增
    std::unique_ptr<detail::CgroupManager> cgroup_mgr;

    explicit Impl(Options opts) : opts(std::move(opts)) {
        // 如果配置了 cgroup_root，初始化 CgroupManager
        if (!this->opts.cgroup_root.empty()) {
            cgroup_mgr = std::make_unique<detail::CgroupManager>(
                this->opts.cgroup_root, this->opts.detect_cgroup_version);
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
    std::string id = impl_->generate_id();

    CELL_LOG_INFO("creating cell id=%s, isolation=%d", id.c_str(),
                  static_cast<int>(config.get_isolation()));

    detail::Cell cell(id, config);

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
        impl_->cgroup_mgr ? &impl_->cgroup_mgr->backend() : nullptr);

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

    it->second.transition_to(CellState::Destroyed);
    impl_->cells.erase(it);
}

void CellManager::destroy_all() {
    std::unique_lock lock(impl_->cells_mutex);
    CELL_LOG_INFO("destroying all cells (%zu)", impl_->cells.size());

    for (auto& [id, cell] : impl_->cells) {
        if (cell.pid() > 0 && cell.state() == CellState::Running) {
            kill(cell.pid(), SIGKILL);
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
