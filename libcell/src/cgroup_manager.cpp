/// @file cgroup_manager.cpp
/// @brief cgroup v2/v1 后端实现
#include "cgroup_manager.hpp"
#include "log.hpp"

#include <cell/errors.hpp>

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <csignal>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;

namespace cell::detail {

// ============================================================
// CgroupV2Backend
// ============================================================

CgroupV2Backend::CgroupV2Backend(std::string cgroup_root)
    : root_(std::move(cgroup_root)) {
    // 确保根目录存在
    std::error_code ec;
    fs::create_directories(root_, ec);
    if (!ec) {
        enable_controllers(root_);
    }
    CELL_LOG_DEBUG("CgroupV2Backend root=%s", root_.c_str());
}

std::string CgroupV2Backend::path(const std::string& cell_id,
                                  const std::string& file) const {
    return root_ + "/" + cell_id + "/" + file;
}

void CgroupV2Backend::write_file(const std::string& filepath,
                                 const std::string& value) {
    std::ofstream f(filepath);
    if (!f) {
        CELL_LOG_ERROR("cgroup write failed: %s: %s", filepath.c_str(),
                       strerror(errno));
        throw CellCreateError("", "cgroup write " + filepath + ": " +
                                      strerror(errno));
    }
    f << value;
    f.flush();
    if (f.fail()) {
        CELL_LOG_ERROR("cgroup write flush failed: %s", filepath.c_str());
        throw CellCreateError("", "cgroup write flush " + filepath);
    }
    CELL_LOG_DEBUG("cgroup write %s = %s", filepath.c_str(), value.c_str());
}

std::string CgroupV2Backend::read_file_content(const std::string& filepath) {
    std::ifstream f(filepath);
    if (!f) {
        return "";
    }
    std::string content;
    std::getline(f, content);
    return content;
}

void CgroupV2Backend::enable_controllers(const std::string& dir) {
    // 尝试启用 memory + pids + cpu 控制器
    std::string ctrl_file = dir + "/cgroup.subtree_control";
    std::ofstream f(ctrl_file);
    if (f) {
        f << "+memory +pids +cpu";
        f.flush();
        CELL_LOG_DEBUG("enabled controllers in %s", dir.c_str());
    }
}

void CgroupV2Backend::create(const std::string& cell_id) {
    std::string cg_path = root_ + "/" + cell_id;
    if (mkdir(cg_path.c_str(), 0755) < 0 && errno != EEXIST) {
        throw CellCreateError(cell_id,
                              "cgroup mkdir failed: " +
                                  std::string(strerror(errno)));
    }
    CELL_LOG_INFO("cgroup created: %s", cg_path.c_str());
}

void CgroupV2Backend::set_limits(const std::string& cell_id,
                                 const ResourceLimits& limits) {
    if (limits.memory_bytes > 0) {
        write_file(path(cell_id, "memory.max"),
                   std::to_string(limits.memory_bytes));
        // 禁用 swap，防止进程用 swap 绕过内存限制
        write_file(path(cell_id, "memory.swap.max"), "0");
    }

    if (limits.max_pids > 0) {
        write_file(path(cell_id, "pids.max"),
                   std::to_string(limits.max_pids));
    }

    if (limits.cpu_percent > 0) {
        // CPU 配额：period = 100000μs (100ms)
        // quota = percent * 1000μs
        uint64_t quota = static_cast<uint64_t>(limits.cpu_percent) * 1000;
        write_file(path(cell_id, "cpu.max"),
                   std::to_string(quota) + " 100000");
    }

    CELL_LOG_INFO("cgroup limits set for %s: mem=%lu pids=%u cpu=%u%%",
                  cell_id.c_str(), limits.memory_bytes, limits.max_pids,
                  limits.cpu_percent);
}

void CgroupV2Backend::attach_process(const std::string& cell_id, pid_t pid) {
    write_file(path(cell_id, "cgroup.procs"), std::to_string(pid));
    CELL_LOG_DEBUG("attached pid %d to cgroup %s", pid, cell_id.c_str());
}

void CgroupV2Backend::freeze(const std::string& cell_id) {
    write_file(path(cell_id, "cgroup.freeze"), "1");
    CELL_LOG_INFO("cgroup frozen: %s", cell_id.c_str());
}

void CgroupV2Backend::unfreeze(const std::string& cell_id) {
    write_file(path(cell_id, "cgroup.freeze"), "0");
    CELL_LOG_INFO("cgroup unfrozen: %s", cell_id.c_str());
}

uint64_t CgroupV2Backend::current_memory(const std::string& cell_id) {
    auto val = read_file_content(path(cell_id, "memory.current"));
    if (val.empty()) return 0;
    try {
        return std::stoull(val);
    } catch (...) {
        return 0;
    }
}

uint64_t CgroupV2Backend::peak_memory(const std::string& cell_id) {
    auto val = read_file_content(path(cell_id, "memory.peak"));
    if (val.empty()) return 0;
    try {
        return std::stoull(val);
    } catch (...) {
        return 0;
    }
}

uint64_t CgroupV2Backend::cpu_usage(const std::string& cell_id) {
    // cpu.stat 格式: usage_usec N\nuser_usec N\nsystem_usec N\n...
    std::ifstream f(path(cell_id, "cpu.stat"));
    if (!f) return 0;
    std::string line;
    while (std::getline(f, line)) {
        auto pos = line.find("usage_usec ");
        if (pos != std::string::npos) {
            try {
                return std::stoull(line.substr(pos + 11));
            } catch (...) {
                return 0;
            }
        }
    }
    return 0;
}

uint32_t CgroupV2Backend::current_pids(const std::string& cell_id) {
    auto val = read_file_content(path(cell_id, "pids.current"));
    if (val.empty()) return 0;
    try {
        return static_cast<uint32_t>(std::stoul(val));
    } catch (...) {
        return 0;
    }
}

bool CgroupV2Backend::oom_occurred(const std::string& cell_id) {
    std::ifstream f(path(cell_id, "memory.events"));
    if (!f) return false;

    std::string line;
    while (std::getline(f, line)) {
        // 格式：oom_kill N
        auto pos = line.find("oom_kill ");
        if (pos != std::string::npos) {
            auto num_start = pos + 9; // len("oom_kill ") = 9
            if (num_start < line.size()) {
                try {
                    int count = std::stoi(line.substr(num_start));
                    if (count > 0) {
                        CELL_LOG_INFO("OOM kill detected for %s (count=%d)",
                                      cell_id.c_str(), count);
                        return true;
                    }
                } catch (...) {}
            }
        }
    }
    return false;
}

void CgroupV2Backend::kill_remaining(const std::string& cell_id) {
    std::string procs_path = path(cell_id, "cgroup.procs");
    std::ifstream f(procs_path);
    if (!f) return;

    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        try {
            pid_t pid = std::stoi(line);
            if (pid > 0) {
                kill(pid, SIGKILL);
                CELL_LOG_DEBUG("killed remaining pid %d in cgroup %s", pid,
                               cell_id.c_str());
            }
        } catch (...) {}
    }
    // 短暂等待让进程退出
    usleep(50000); // 50ms
}

void CgroupV2Backend::destroy(const std::string& cell_id) {
    std::string cg_path = root_ + "/" + cell_id;

    // 先杀残留进程
    kill_remaining(cell_id);

    // 删除 cgroup 目录
    std::error_code ec;
    if (fs::exists(cg_path, ec)) {
        if (rmdir(cg_path.c_str()) < 0) {
            // cgroup 可能还有子进程没完全退出，重试
            usleep(100000); // 100ms
            kill_remaining(cell_id);
            if (rmdir(cg_path.c_str()) < 0) {
                CELL_LOG_WARN("cgroup rmdir %s failed: %s", cg_path.c_str(),
                              strerror(errno));
                return;
            }
        }
        CELL_LOG_INFO("cgroup destroyed: %s", cg_path.c_str());
    }
}

void CgroupV2Backend::reset(const std::string& cell_id) {
    // 重置 memory.peak（kernel 5.12+: 写任意值即可重置）
    std::string peak_path = path(cell_id, "memory.peak");
    std::ofstream peak_f(peak_path);
    if (peak_f) {
        peak_f << "0";
        peak_f.flush();
    }
    // cpu.stat 由内核维护，无法直接重置
    // 但重置后读取的值是累积的，调用者需在 attach 前记录基线
    CELL_LOG_DEBUG("cgroup reset: %s", cell_id.c_str());
}

// ============================================================
// CgroupV1Backend
// ============================================================

CgroupV1Backend::CgroupV1Backend(std::string cgroup_root)
    : root_(std::move(cgroup_root)) {
    CELL_LOG_DEBUG("CgroupV1Backend root=%s", root_.c_str());
}

std::string CgroupV1Backend::controller_path(const std::string& controller,
                                             const std::string& cell_id,
                                             const std::string& file) const {
    // v1: /sys/fs/cgroup/{controller}/cell/{cell_id}/{file}
    return root_ + "/" + controller + "/cell/" + cell_id + "/" + file;
}

void CgroupV1Backend::write_file(const std::string& filepath,
                                 const std::string& value) {
    std::ofstream f(filepath);
    if (!f) {
        CELL_LOG_ERROR("cgroup v1 write failed: %s: %s", filepath.c_str(),
                       strerror(errno));
        throw CellCreateError("", "cgroup v1 write " + filepath + ": " +
                                      strerror(errno));
    }
    f << value;
    f.flush();
}

std::string CgroupV1Backend::read_file_content(const std::string& filepath) {
    std::ifstream f(filepath);
    if (!f) return "";
    std::string content;
    std::getline(f, content);
    return content;
}

void CgroupV1Backend::create(const std::string& cell_id) {
    // v1 需要在每个控制器下创建目录
    const char* controllers[] = {"memory", "pids", "cpu"};
    for (const auto& ctrl : controllers) {
        std::string dir = root_ + "/" + ctrl + "/cell/" + cell_id;
        std::error_code ec;
        fs::create_directories(dir, ec);
        if (ec) {
            CELL_LOG_WARN("cgroup v1 mkdir %s failed: %s", dir.c_str(),
                          ec.message().c_str());
        }
    }
    CELL_LOG_INFO("cgroup v1 created for %s", cell_id.c_str());
}

void CgroupV1Backend::set_limits(const std::string& cell_id,
                                 const ResourceLimits& limits) {
    if (limits.memory_bytes > 0) {
        write_file(
            controller_path("memory", cell_id, "memory.limit_in_bytes"),
            std::to_string(limits.memory_bytes));
        // 禁用 swap，防止进程用 swap 绕过内存限制
        write_file(
            controller_path("memory", cell_id, "memory.memsw.limit_in_bytes"),
            std::to_string(limits.memory_bytes));
    }

    if (limits.max_pids > 0) {
        write_file(controller_path("pids", cell_id, "pids.max"),
                   std::to_string(limits.max_pids));
    }

    if (limits.cpu_percent > 0) {
        uint64_t quota = static_cast<uint64_t>(limits.cpu_percent) * 1000;
        write_file(controller_path("cpu", cell_id, "cpu.cfs_quota_us"),
                   std::to_string(quota));
        write_file(controller_path("cpu", cell_id, "cpu.cfs_period_us"),
                   "100000");
    }
}

void CgroupV1Backend::attach_process(const std::string& cell_id, pid_t pid) {
    const char* controllers[] = {"memory", "pids", "cpu"};
    for (const auto& ctrl : controllers) {
        std::string tasks_path = controller_path(ctrl, cell_id, "tasks");
        std::ofstream f(tasks_path);
        if (f) {
            f << pid;
        }
    }
}

void CgroupV1Backend::freeze(const std::string& cell_id) {
    // v1 freezer controller
    std::string path = root_ + "/freezer/cell/" + cell_id + "/freezer.state";
    std::ofstream f(path);
    if (f) f << "FROZEN";
}

void CgroupV1Backend::unfreeze(const std::string& cell_id) {
    std::string path = root_ + "/freezer/cell/" + cell_id + "/freezer.state";
    std::ofstream f(path);
    if (f) f << "THAWED";
}

uint64_t CgroupV1Backend::current_memory(const std::string& cell_id) {
    auto val = read_file_content(
        controller_path("memory", cell_id, "memory.usage_in_bytes"));
    if (val.empty()) return 0;
    try { return std::stoull(val); } catch (...) { return 0; }
}

uint64_t CgroupV1Backend::peak_memory(const std::string& cell_id) {
    auto val = read_file_content(
        controller_path("memory", cell_id, "memory.max_usage_in_bytes"));
    if (val.empty()) return 0;
    try { return std::stoull(val); } catch (...) { return 0; }
}

uint64_t CgroupV1Backend::cpu_usage(const std::string& cell_id) {
    // cpuacct.usage is in nanoseconds
    auto val = read_file_content(
        controller_path("cpuacct", cell_id, "cpuacct.usage"));
    if (val.empty()) return 0;
    try { return std::stoull(val) / 1000; } catch (...) { return 0; }
}

uint32_t CgroupV1Backend::current_pids(const std::string& cell_id) {
    auto val = read_file_content(
        controller_path("pids", cell_id, "pids.current"));
    if (val.empty()) return 0;
    try { return static_cast<uint32_t>(std::stoul(val)); } catch (...) { return 0; }
}

bool CgroupV1Backend::oom_occurred(const std::string& cell_id) {
    auto val = read_file_content(
        controller_path("memory", cell_id, "memory.oom_control"));
    return val.find("oom_kill 1") != std::string::npos ||
           val.find("under_oom 1") != std::string::npos;
}

void CgroupV1Backend::kill_remaining_v1(const std::string& cell_id) {
    std::string tasks_path =
        controller_path("memory", cell_id, "tasks");
    std::ifstream f(tasks_path);
    if (!f) return;
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        try {
            pid_t pid = std::stoi(line);
            if (pid > 0) kill(pid, SIGKILL);
        } catch (...) {}
    }
    usleep(50000);
}

void CgroupV1Backend::destroy(const std::string& cell_id) {
    kill_remaining_v1(cell_id);

    const char* controllers[] = {"memory", "pids", "cpu", "freezer"};
    for (const auto& ctrl : controllers) {
        std::string dir = root_ + "/" + ctrl + "/cell/" + cell_id;
        std::error_code ec;
        if (fs::exists(dir, ec)) {
            rmdir(dir.c_str());
        }
    }
    CELL_LOG_INFO("cgroup v1 destroyed for %s", cell_id.c_str());
}

void CgroupV1Backend::reset(const std::string& cell_id) {
    // v1: 重置 memory.max_usage_in_bytes（写 0 即可）
    std::string peak_path =
        controller_path("memory", cell_id, "memory.max_usage_in_bytes");
    std::ofstream peak_f(peak_path);
    if (peak_f) {
        peak_f << "0";
        peak_f.flush();
    }
    // cpuacct.usage: 写 0 重置
    std::string cpu_path =
        controller_path("cpuacct", cell_id, "cpuacct.usage");
    std::ofstream cpu_f(cpu_path);
    if (cpu_f) {
        cpu_f << "0";
        cpu_f.flush();
    }
    CELL_LOG_DEBUG("cgroup v1 reset: %s", cell_id.c_str());
}

// ============================================================
// CgroupManager
// ============================================================

int CgroupManager::detect_version() {
    // 检查 /sys/fs/cgroup 是否是 cgroup2 类型
    std::ifstream f("/proc/filesystems");
    if (!f) return 2; // 默认假设 v2

    // 检查是否有 cgroup2 挂载
    std::ifstream mounts("/proc/mounts");
    std::string line;
    while (std::getline(mounts, line)) {
        if (line.find("cgroup2") != std::string::npos) {
            CELL_LOG_INFO("detected cgroup v2");
            return 2;
        }
    }

    CELL_LOG_INFO("detected cgroup v1");
    return 1;
}

CgroupManager::CgroupManager(const std::string& cgroup_root,
                               bool auto_detect) {
    int version = auto_detect ? detect_version() : 2;

    if (version == 2) {
        backend_ = std::make_unique<CgroupV2Backend>(cgroup_root);
    } else {
        backend_ = std::make_unique<CgroupV1Backend>(cgroup_root);
    }
}

std::string CgroupManager::detect_user_cgroup_root() {
    // 1. 环境变量覆盖
    const char* env = getenv("CELL_CGROUP_ROOT");
    if (env && *env) {
        std::string path(env);
        std::error_code ec;
        fs::create_directories(path, ec);
        if (!ec || fs::exists(path, ec)) {
            // 测试可写性
            std::string test_file = path + "/.cell_write_test";
            std::ofstream f(test_file);
            if (f) {
                f.close();
                fs::remove(test_file, ec);
                CELL_LOG_INFO("user cgroup root from env: %s", path.c_str());
                return path;
            }
        }
    }

    // 2. systemd 委托的用户 cgroup
    uid_t uid = getuid();
    std::string uid_str = std::to_string(uid);

    std::vector<std::string> candidates = {
        "/sys/fs/cgroup/user.slice/user-" + uid_str +
            ".slice/user@" + uid_str + ".service/cell",
        "/sys/fs/cgroup/user.slice/user-" + uid_str + ".slice/cell",
    };

    for (const auto& candidate : candidates) {
        // 检查父目录是否存在且可写
        fs::path parent = fs::path(candidate).parent_path();
        std::error_code ec;
        if (!fs::exists(parent, ec)) continue;

        // 尝试创建 cell 子目录
        fs::create_directories(candidate, ec);
        if (ec) continue;

        // 测试可写性
        std::string test_file = candidate + "/.cell_write_test";
        std::ofstream f(test_file);
        if (f) {
            f.close();
            fs::remove(test_file, ec);
            CELL_LOG_INFO("user cgroup root detected: %s",
                          candidate.c_str());
            return candidate;
        }
        // 不可写，继续下一个
    }

    CELL_LOG_WARN("no writable user cgroup root found, "
                  "cgroup will be disabled in rootless mode");
    return "";
}

} // namespace cell::detail
