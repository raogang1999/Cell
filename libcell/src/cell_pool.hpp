/// @file cell_pool.hpp
/// @brief 容器对象池 — 预创建 + 复用，降低创建延迟
#pragma once

#include <cell/config.hpp>
#include <mutex>
#include <queue>
#include <string>

namespace cell::detail {

/// 预创建容器池
///
/// 池中维护预分配的容器 ID，acquire() 取出、release() 归还。
/// 当 CellManager::Options::pool_size > 0 时启用。
class CellPool {
  public:
    /// @param pool_size  池大小
    /// @param template_config 池内容器的模板配置
    explicit CellPool(size_t pool_size, const CellConfig& template_config);
    ~CellPool() = default;

    CellPool(const CellPool&) = delete;
    CellPool& operator=(const CellPool&) = delete;

    /// 从池中取出一个预分配的容器 ID
    /// @returns 容器 ID，pool 为空时返回空字符串
    std::string acquire();

    /// 归还容器 ID 到池中
    void release(const std::string& cell_id);

    /// 当前可用容器数
    size_t available() const;

    /// 池模板配置
    const CellConfig& template_config() const { return template_config_; }

  private:
    std::queue<std::string> pool_;
    mutable std::mutex mutex_;
    CellConfig template_config_;
    size_t max_size_;
};

} // namespace cell::detail
