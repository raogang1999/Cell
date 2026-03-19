/// @file cgroup_manager.hpp
/// @brief cgroup v1/v2 资源限制（Strategy Pattern）
#pragma once

#include <cell/config.hpp>
#include <memory>
#include <string>
#include <sys/types.h>

namespace cell::detail {

/// cgroup 后端接口（屏蔽 v1/v2 差异）
class CgroupBackend {
  public:
    virtual ~CgroupBackend() = default;

    /// 创建 cgroup 目录
    virtual void create(const std::string& cell_id) = 0;

    /// 设置资源限制
    virtual void set_limits(const std::string& cell_id,
                            const ResourceLimits& limits) = 0;

    /// 将进程加入 cgroup
    virtual void attach_process(const std::string& cell_id, pid_t pid) = 0;

    /// 冻结 cgroup 内所有进程
    virtual void freeze(const std::string& cell_id) = 0;

    /// 恢复
    virtual void unfreeze(const std::string& cell_id) = 0;

    /// 读取当前内存使用（字节）
    virtual uint64_t current_memory(const std::string& cell_id) = 0;

    /// 读取内存峰值（字节）
    virtual uint64_t peak_memory(const std::string& cell_id) = 0;

    /// 读取 CPU 使用时间（微秒）
    virtual uint64_t cpu_usage(const std::string& cell_id) = 0;

    /// 读取当前进程数
    virtual uint32_t current_pids(const std::string& cell_id) = 0;

    /// 检查是否发生 OOM kill
    virtual bool oom_occurred(const std::string& cell_id) = 0;

    /// 清理：杀死残留进程 + 删除 cgroup 目录
    virtual void destroy(const std::string& cell_id) = 0;

    /// 重置 cgroup 统计信息（用于池化复用，避免 destroy+create）
    virtual void reset(const std::string& cell_id) = 0;
};

/// cgroup v2 实现
class CgroupV2Backend : public CgroupBackend {
  public:
    explicit CgroupV2Backend(std::string cgroup_root);

    void create(const std::string& cell_id) override;
    void set_limits(const std::string& cell_id,
                    const ResourceLimits& limits) override;
    void attach_process(const std::string& cell_id, pid_t pid) override;
    void freeze(const std::string& cell_id) override;
    void unfreeze(const std::string& cell_id) override;
    uint64_t current_memory(const std::string& cell_id) override;
    uint64_t peak_memory(const std::string& cell_id) override;
    uint64_t cpu_usage(const std::string& cell_id) override;
    uint32_t current_pids(const std::string& cell_id) override;
    bool oom_occurred(const std::string& cell_id) override;
    void destroy(const std::string& cell_id) override;
    void reset(const std::string& cell_id) override;

  private:
    std::string root_; // e.g. "/sys/fs/cgroup/cell"

    /// 拼接 cgroup 文件完整路径
    std::string path(const std::string& cell_id,
                     const std::string& file) const;

    /// 写 cgroup 文件
    static void write_file(const std::string& filepath,
                           const std::string& value);

    /// 读 cgroup 文件
    static std::string read_file_content(const std::string& filepath);

    /// 启用子树控制器
    void enable_controllers(const std::string& dir);

    /// 杀死 cgroup 内残留进程
    void kill_remaining(const std::string& cell_id);
};

/// cgroup v1 实现（降级兼容）
class CgroupV1Backend : public CgroupBackend {
  public:
    explicit CgroupV1Backend(std::string cgroup_root);

    void create(const std::string& cell_id) override;
    void set_limits(const std::string& cell_id,
                    const ResourceLimits& limits) override;
    void attach_process(const std::string& cell_id, pid_t pid) override;
    void freeze(const std::string& cell_id) override;
    void unfreeze(const std::string& cell_id) override;
    uint64_t current_memory(const std::string& cell_id) override;
    uint64_t peak_memory(const std::string& cell_id) override;
    uint64_t cpu_usage(const std::string& cell_id) override;
    uint32_t current_pids(const std::string& cell_id) override;
    bool oom_occurred(const std::string& cell_id) override;
    void destroy(const std::string& cell_id) override;
    void reset(const std::string& cell_id) override;

  private:
    std::string root_;

    std::string controller_path(const std::string& controller,
                                const std::string& cell_id,
                                const std::string& file) const;

    static void write_file(const std::string& filepath,
                           const std::string& value);
    static std::string read_file_content(const std::string& filepath);
    void kill_remaining_v1(const std::string& cell_id);
};

/// 管理器：自动检测版本 + 持有后端
class CgroupManager {
  public:
    /// @param cgroup_root cgroup 挂载根路径
    /// @param auto_detect 是否自动检测 v1/v2
    explicit CgroupManager(const std::string& cgroup_root,
                           bool auto_detect = true);

    CgroupBackend& backend() { return *backend_; }

    /// 检测 cgroup 版本（返回 1 或 2）
    static int detect_version();

    /// 探测用户委托的 cgroup 子树路径（rootless 模式）
    /// 查找顺序：
    ///  1. CELL_CGROUP_ROOT 环境变量
    ///  2. /sys/fs/cgroup/user.slice/user-$UID.slice/user@$UID.service/cell
    ///  3. /sys/fs/cgroup/user.slice/user-$UID.slice/cell
    /// @returns 可写的 cgroup 路径，或空串表示未找到
    static std::string detect_user_cgroup_root();

  private:
    std::unique_ptr<CgroupBackend> backend_;
};

} // namespace cell::detail
