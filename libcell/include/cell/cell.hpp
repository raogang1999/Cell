/// @file cell/cell.hpp
/// @brief Cell 库主入口 — 用户只需 #include <cell/cell.hpp>
#pragma once

#include <cell/config.hpp>
#include <cell/errors.hpp>
#include <cell/handle.hpp>
#include <cell/result.hpp>

#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace cell {

class CellManager {
  public:
    struct Options {
        std::string cgroup_root = "/sys/fs/cgroup/cell";
        std::string rootfs_path;       // 空 = 不使用 pivot_root
        size_t pool_size = 0;          // 0 = 不池化
        bool detect_cgroup_version = true;
    };

    CellManager();
    explicit CellManager(Options opts);
    ~CellManager();

    CellManager(const CellManager&) = delete;
    CellManager& operator=(const CellManager&) = delete;
    CellManager(CellManager&&) noexcept;
    CellManager& operator=(CellManager&&) noexcept;

    /// 创建容器，返回容器 ID
    std::string create(const CellConfig& config);

    /// 在容器中执行命令（同步阻塞）
    ExecResult exec(
        const std::string& cell_id, const std::string& command,
        const std::vector<std::string>& args = {},
        std::chrono::milliseconds timeout = std::chrono::milliseconds{0});

    /// 冻结容器
    void freeze(const std::string& cell_id);

    /// 恢复容器
    void unfreeze(const std::string& cell_id);

    /// 销毁单个容器
    void destroy(const std::string& cell_id);

    /// 销毁所有容器
    void destroy_all();

    /// 查询容器状态
    CellHandle get_handle(const std::string& cell_id) const;

    /// 列出活跃容器
    std::vector<std::string> list_active() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace cell
