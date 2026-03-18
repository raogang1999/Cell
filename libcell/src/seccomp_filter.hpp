/// @file seccomp_filter.hpp
/// @brief Seccomp-BPF 系统调用过滤器
#pragma once

#include <cell/config.hpp>

#include <cstddef>
#include <vector>

struct sock_filter; // forward declaration

namespace cell::detail {

class SeccompFilter {
  public:
    /// 根据 profile 安装 seccomp 过滤器（在子进程中调用）
    static void apply(SeccompProfile profile);

    /// 返回指定 profile 的 BPF 指令数
    static size_t instruction_count(SeccompProfile profile);

  private:
    /// 构建黑名单过滤器：禁止 ~15 个危险系统调用
    static std::vector<struct sock_filter> build_permissive();

    /// 构建白名单过滤器：只允许 ~60 个安全系统调用
    static std::vector<struct sock_filter> build_strict();

    /// 加载 BPF 过滤器到当前进程
    static void load_filter(const std::vector<struct sock_filter>& filter);
};

} // namespace cell::detail
