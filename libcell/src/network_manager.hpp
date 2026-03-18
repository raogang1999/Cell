/// @file network_manager.hpp
/// @brief 网络隔离管理 — veth pair + bridge + NAT
#pragma once

#include <cstdint>
#include <string>
#include <sys/types.h>

namespace cell::detail {

class NetworkManager {
  public:
    /// 宿主机侧网络设置：创建 veth pair，一端接网桥
    static void setup_host_side(
        const std::string& cell_id,
        pid_t child_pid,
        const std::string& bridge_name = "nexus-br0",
        const std::string& bridge_subnet = "10.200.0.1/24");

    /// 容器侧网络设置（在子进程中调用）
    static void setup_container_side(
        const std::string& ip = "10.200.0.2/24",
        const std::string& gateway = "10.200.0.1");

    /// 清理网络资源（删除 veth pair）
    static void cleanup(const std::string& cell_id);

    /// 确保网桥存在
    static void ensure_bridge(
        const std::string& bridge_name = "nexus-br0",
        const std::string& bridge_subnet = "10.200.0.1/24");

    /// 根据 cell index 分配 IP
    static std::string allocate_ip(const std::string& subnet_base,
                                   uint32_t cell_index);

  private:
    /// 执行 ip 命令
    static int run_ip_cmd(const std::string& args);

    /// 生成 veth 名称（截断到 15 字符限制）
    static std::string veth_name(const std::string& cell_id);
};

} // namespace cell::detail
