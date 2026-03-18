/// @file network_manager.cpp
/// @brief 网络隔离实现 — veth + bridge + NAT
#include "network_manager.hpp"
#include "log.hpp"

#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

namespace cell::detail {

std::string NetworkManager::veth_name(const std::string& cell_id) {
    // Linux 网络接口名最长 15 字符：veth- + 前10位ID
    std::string name = "veth-" + cell_id.substr(0, 10);
    if (name.size() > 15) name.resize(15);
    return name;
}

int NetworkManager::run_ip_cmd(const std::string& args) {
    std::string cmd = "ip " + args + " 2>&1";
    FILE* fp = popen(cmd.c_str(), "r");
    if (!fp) {
        CELL_LOG_ERROR("popen(ip %s) failed: %s", args.c_str(),
                       strerror(errno));
        return -1;
    }

    // 读取输出（用于日志）
    std::string output;
    char buf[256];
    while (fgets(buf, sizeof(buf), fp)) {
        output += buf;
    }

    int status = pclose(fp);
    int ret = WIFEXITED(status) ? WEXITSTATUS(status) : -1;

    if (ret != 0 && !output.empty()) {
        // 去掉尾部换行
        while (!output.empty() && output.back() == '\n') output.pop_back();
        CELL_LOG_WARN("ip %s → exit %d: %s", args.c_str(), ret,
                      output.c_str());
    }

    return ret;
}

void NetworkManager::ensure_bridge(const std::string& bridge_name,
                                   const std::string& bridge_subnet) {
    // 检查网桥是否已存在
    std::string check = "link show " + bridge_name;
    if (run_ip_cmd(check) == 0) {
        CELL_LOG_DEBUG("bridge %s already exists", bridge_name.c_str());
        return;
    }

    // 创建网桥
    run_ip_cmd("link add " + bridge_name + " type bridge");
    run_ip_cmd("addr add " + bridge_subnet + " dev " + bridge_name);
    run_ip_cmd("link set " + bridge_name + " up");

    // 开启 IP 转发
    std::ofstream ip_fwd("/proc/sys/net/ipv4/ip_forward");
    if (ip_fwd) {
        ip_fwd << "1";
        ip_fwd.flush();
    }

    // 设置 NAT（如果尚未设置）
    // 只在没有相同规则时添加
    std::string nat_check = "iptables -t nat -C POSTROUTING -s " +
                            bridge_subnet + " ! -o " + bridge_name +
                            " -j MASQUERADE 2>/dev/null";
    if (system(nat_check.c_str()) != 0) {
        std::string nat_cmd = "iptables -t nat -A POSTROUTING -s " +
                              bridge_subnet + " ! -o " + bridge_name +
                              " -j MASQUERADE";
        if (system(nat_cmd.c_str()) != 0) {
            CELL_LOG_WARN("failed to set NAT rule for %s",
                          bridge_name.c_str());
        }
    }

    CELL_LOG_INFO("bridge %s created with subnet %s", bridge_name.c_str(),
                  bridge_subnet.c_str());
}

void NetworkManager::setup_host_side(const std::string& cell_id,
                                     pid_t child_pid,
                                     const std::string& bridge_name,
                                     const std::string& bridge_subnet) {
    std::string veth_host = veth_name(cell_id);
    std::string veth_peer = "eth0";

    // 1. 确保网桥存在
    ensure_bridge(bridge_name, bridge_subnet);

    // 2. 创建 veth pair
    std::string create_cmd = "link add " + veth_host +
                             " type veth peer name " + veth_peer;
    if (run_ip_cmd(create_cmd) != 0) {
        CELL_LOG_ERROR("failed to create veth pair for %s", cell_id.c_str());
        return;
    }

    // 3. 将 peer 端移入容器的网络命名空间
    std::string move_cmd = "link set " + veth_peer + " netns " +
                           std::to_string(child_pid);
    if (run_ip_cmd(move_cmd) != 0) {
        CELL_LOG_ERROR("failed to move %s to ns of pid %d",
                       veth_peer.c_str(), child_pid);
        // 清理已创建的 veth
        run_ip_cmd("link delete " + veth_host);
        return;
    }

    // 4. 宿主机侧：启用 veth 并加入网桥
    run_ip_cmd("link set " + veth_host + " up");
    run_ip_cmd("link set " + veth_host + " master " + bridge_name);

    CELL_LOG_INFO("host-side network setup for %s: %s → %s",
                  cell_id.c_str(), veth_host.c_str(), bridge_name.c_str());
}

void NetworkManager::setup_container_side(const std::string& ip,
                                          const std::string& gateway) {
    // 在容器网络命名空间内执行
    // 使用 nsenter 或直接操作（这里用 ip 命令）

    // 由于在子进程中调用，网络命名空间已经是容器的
    run_ip_cmd("addr add " + ip + " dev eth0");
    run_ip_cmd("link set eth0 up");
    run_ip_cmd("link set lo up");
    run_ip_cmd("route add default via " + gateway);

    CELL_LOG_INFO("container-side network: ip=%s gw=%s", ip.c_str(),
                  gateway.c_str());
}

void NetworkManager::cleanup(const std::string& cell_id) {
    std::string veth_host = veth_name(cell_id);

    // 删除 veth pair（会自动删除对端）
    if (run_ip_cmd("link delete " + veth_host) == 0) {
        CELL_LOG_INFO("network cleanup for %s: deleted %s",
                      cell_id.c_str(), veth_host.c_str());
    }
    // 删除失败也不报错 — 容器退出后 veth 可能已自动清理
}

std::string NetworkManager::allocate_ip(const std::string& subnet_base,
                                        uint32_t cell_index) {
    // subnet_base = "10.200.0" → 返回 "10.200.0.{2+index}/24"
    // .1 保留给网桥，容器从 .2 开始
    uint32_t host = 2 + cell_index;
    if (host > 254) host = 254; // 防止溢出 /24
    return subnet_base + "." + std::to_string(host) + "/24";
}

} // namespace cell::detail
