/// @file cell_pool.cpp
/// @brief 容器对象池实现
#include "cell_pool.hpp"
#include "log.hpp"

namespace cell::detail {

CellPool::CellPool(size_t pool_size, const CellConfig& template_config)
    : template_config_(template_config), max_size_(pool_size) {
    CELL_LOG_INFO("CellPool created, max_size=%zu", max_size_);
}

std::string CellPool::acquire() {
    std::lock_guard lock(mutex_);
    if (pool_.empty()) {
        return {};
    }
    auto id = std::move(pool_.front());
    pool_.pop();
    CELL_LOG_DEBUG("pool acquire: %s (remaining=%zu)", id.c_str(),
                   pool_.size());
    return id;
}

void CellPool::release(const std::string& cell_id) {
    std::lock_guard lock(mutex_);
    if (pool_.size() < max_size_) {
        pool_.push(cell_id);
        CELL_LOG_DEBUG("pool release: %s (available=%zu)", cell_id.c_str(),
                       pool_.size());
    } else {
        CELL_LOG_DEBUG("pool full, discarding %s", cell_id.c_str());
    }
}

size_t CellPool::available() const {
    std::lock_guard lock(mutex_);
    return pool_.size();
}

} // namespace cell::detail
