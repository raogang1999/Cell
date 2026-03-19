#include "cell_executor.hpp"
#include "cgroup_manager.hpp"
#include "guards.hpp"
#include "isolation_strategy.hpp"
#include "log.hpp"
#include "mount_manager.hpp"
#include "namespace_manager.hpp"
#include "seccomp_filter.hpp"

#include <cell/errors.hpp>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <sys/syscall.h>
#include <sys/timerfd.h>
#include <sys/wait.h>
#include <unistd.h>

namespace cell::detail {

std::string CellExecutor::read_all(int fd) {
    std::string result;
    char buf[4096];
    ssize_t n;
    while ((n = read(fd, buf, sizeof(buf))) > 0) {
        result.append(buf, static_cast<size_t>(n));
    }
    return result;
}

int CellExecutor::child_entry(const std::string& cell_id,
                              const CellConfig& config,
                              const std::string& rootfs_path,
                              const std::string& command,
                              const std::vector<std::string>& args,
                              int stdout_fd, int stderr_fd) {
    // 1. 重定向 stdout/stderr 到管道
    dup2(stdout_fd, STDOUT_FILENO);
    dup2(stderr_fd, STDERR_FILENO);
    close(stdout_fd);
    close(stderr_fd);

    // 2. 通过 Strategy 执行隔离设置（hostname, mount, network, seccomp 等）
    auto strategy = make_strategy(config.get_isolation());
    strategy->setup_child(cell_id, config, rootfs_path);

    // 3. 设置环境变量
    for (const auto& [key, value] : config.get_env()) {
        setenv(key.c_str(), value.c_str(), 1);
    }

    // 4. Partial 隔离也可配置独立 seccomp（不限于 Full）
    if (config.get_isolation() == IsolationLevel::Partial &&
        config.get_seccomp() != SeccompProfile::Disabled) {
        SeccompFilter::apply(config.get_seccomp());
    }

    // 5. execvp
    std::vector<const char*> argv;
    argv.push_back(command.c_str());
    for (const auto& a : args) {
        argv.push_back(a.c_str());
    }
    argv.push_back(nullptr);

    execvp(command.c_str(), const_cast<char* const*>(argv.data()));

    // exec 失败才会到这里
    fprintf(stderr, "execvp(%s) failed: %s\n", command.c_str(),
            strerror(errno));
    return 127;
}

ExecResult CellExecutor::wait_for_child(pid_t child_pid,
                                        std::chrono::milliseconds timeout,
                                        int stdout_read_fd,
                                        int stderr_read_fd,
                                        CgroupBackend* cgroup,
                                        const std::string& cell_id) {
    ExecResult result;
    auto start = std::chrono::steady_clock::now();

    // pidfd_open：获取子进程的 pollable fd，替代 waitpid 轮询
    int pid_fd = static_cast<int>(syscall(__NR_pidfd_open, child_pid, 0));
    if (pid_fd < 0) {
        CELL_LOG_WARN("pidfd_open failed: %s, falling back to waitpid",
                      strerror(errno));
    }

    // 设置超时 (timerfd)
    int timer_fd = -1;
    if (timeout.count() > 0) {
        timer_fd = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC);
        if (timer_fd >= 0) {
            struct itimerspec ts{};
            ts.it_value.tv_sec = timeout.count() / 1000;
            ts.it_value.tv_nsec = (timeout.count() % 1000) * 1000000;
            timerfd_settime(timer_fd, 0, &ts, nullptr);
        }
    }

    // poll 竞赛等待：子进程退出 (pidfd) vs 超时 (timerfd)
    bool timed_out = false;
    int status = 0;

    if (pid_fd >= 0) {
        // 优化路径：pidfd + poll — 零 CPU 轮询，零延迟唤醒
        struct pollfd pfds[2];
        nfds_t nfds = 0;

        pfds[nfds].fd = pid_fd;
        pfds[nfds].events = POLLIN;
        ++nfds;

        if (timer_fd >= 0) {
            pfds[nfds].fd = timer_fd;
            pfds[nfds].events = POLLIN;
            ++nfds;
        }

        int pret = poll(pfds, nfds, -1); // 阻塞等待，无 CPU 浪费
        if (pret > 0) {
            // 检查是否超时
            if (nfds > 1 && (pfds[1].revents & POLLIN)) {
                // timerfd 先触发 — 超时
                CELL_LOG_WARN("cell child pid=%d timed out, killing",
                              child_pid);
                kill(child_pid, SIGTERM);
                usleep(2000000);
                kill(child_pid, SIGKILL);
                waitpid(child_pid, &status, 0);
                timed_out = true;
            } else {
                // pidfd 可读 — 子进程已退出
                waitpid(child_pid, &status, 0);
            }
        } else {
            // poll 错误，fallback
            CELL_LOG_WARN("poll(pidfd) failed: %s", strerror(errno));
            waitpid(child_pid, &status, 0);
        }
        close(pid_fd);
    } else {
        // 降级路径：pidfd_open 不可用，使用 waitpid 轮询
        while (true) {
            int ret = waitpid(child_pid, &status, WNOHANG);
            if (ret > 0) break;
            if (ret < 0) {
                CELL_LOG_ERROR("waitpid failed: %s", strerror(errno));
                break;
            }
            if (timer_fd >= 0) {
                struct pollfd pfd{};
                pfd.fd = timer_fd;
                pfd.events = POLLIN;
                int pret = poll(&pfd, 1, 100);
                if (pret > 0 && (pfd.revents & POLLIN)) {
                    CELL_LOG_WARN("cell child pid=%d timed out, killing",
                                  child_pid);
                    kill(child_pid, SIGTERM);
                    usleep(2000000);
                    kill(child_pid, SIGKILL);
                    waitpid(child_pid, &status, 0);
                    timed_out = true;
                    break;
                }
            } else {
                usleep(10000);
            }
        }
    }

    if (timer_fd >= 0) {
        close(timer_fd);
    }

    // 读取 stdout/stderr
    result.stdout_data = read_all(stdout_read_fd);
    result.stderr_data = read_all(stderr_read_fd);
    close(stdout_read_fd);
    close(stderr_read_fd);

    // 解析退出状态
    auto end = std::chrono::steady_clock::now();
    result.usage.wall_time_us =
        std::chrono::duration_cast<std::chrono::microseconds>(end - start)
            .count();

    // 读取 cgroup 资源使用情况
    if (cgroup && !cell_id.empty()) {
        result.usage.peak_memory_bytes = cgroup->peak_memory(cell_id);
        result.usage.cpu_time_us = cgroup->cpu_usage(cell_id);
    }

    if (timed_out) {
        result.reason = ExitReason::TimeoutKilled;
        result.exit_code = -1;
    } else if (WIFEXITED(status)) {
        result.exit_code = WEXITSTATUS(status);
        if (result.exit_code == 127) {
            result.reason = ExitReason::ExecFailed;
        } else if (cgroup && !cell_id.empty() &&
                   cgroup->oom_occurred(cell_id)) {
            // 子进程被 OOM kill，但 shell 正常退出（exit code 137 = 128+SIGKILL）
            result.reason = ExitReason::OOMKilled;
            CELL_LOG_INFO("cell %s killed by OOM (exit=%d)",
                          cell_id.c_str(), result.exit_code);
        } else {
            result.reason = ExitReason::Normal;
        }
    } else if (WIFSIGNALED(status)) {
        result.exit_code = -1;
        int sig = WTERMSIG(status);
        if (sig == SIGKILL) {
            // 检查是否是 OOM kill
            if (cgroup && !cell_id.empty() &&
                cgroup->oom_occurred(cell_id)) {
                result.reason = ExitReason::OOMKilled;
                CELL_LOG_INFO("cell %s killed by OOM", cell_id.c_str());
            } else {
                result.reason = ExitReason::SignalKilled;
            }
        } else if (sig == SIGSYS) {
            result.reason = ExitReason::SeccompKilled;
        } else {
            result.reason = ExitReason::SignalKilled;
        }
    }

    return result;
}

ExecResult CellExecutor::run(const std::string& cell_id,
                             const CellConfig& config,
                             const std::string& rootfs_path,
                             const std::string& command,
                             const std::vector<std::string>& args,
                             std::chrono::milliseconds timeout,
                             CgroupBackend* cgroup,
                             bool reuse_cgroup) {
    CELL_LOG_INFO("exec in cell %s: %s", cell_id.c_str(), command.c_str());

    // 创建 stdout/stderr 管道
    int stdout_pipe[2];
    int stderr_pipe[2];

    if (pipe(stdout_pipe) < 0 || pipe(stderr_pipe) < 0) {
        throw CellCreateError(cell_id,
                              "pipe() failed: " + std::string(strerror(errno)));
    }

    // 确定 clone flags（通过 Strategy）
    auto strategy = make_strategy(config.get_isolation());
    int clone_flags = strategy->clone_flags();

    // Rootless: 判断是否需要 CLONE_NEWUSER
    bool need_userns = false;
    if (config.get_rootless() == RootlessMode::ForceOn) {
        need_userns = true;
    } else if (config.get_rootless() == RootlessMode::Auto) {
        need_userns = (getuid() != 0);
    }
    if (need_userns) {
        clone_flags |= CLONE_NEWUSER;
        // Rootless: 移除 CLONE_NEWNET（无法在 User NS 中创建网络 NS）
        clone_flags &= ~CLONE_NEWNET;
        CELL_LOG_INFO("rootless mode: adding CLONE_NEWUSER, "
                      "removing CLONE_NEWNET for cell %s",
                      cell_id.c_str());
    }

    // 同步管道：父进程完成 uid/gid 映射 + cgroup 设置后通知子进程开始执行
    // 解决竞态：子进程必须在 id maps 写入和 cgroup 加入之后才开始 execvp
    int sync_pipe[2] = {-1, -1};
    bool need_cgroup_sync = false;
    if (cgroup) {
        const auto& limits = config.get_resources();
        need_cgroup_sync = limits.memory_bytes > 0 ||
                           limits.max_pids > 0 || limits.cpu_percent > 0;
    }
    bool need_sync = need_cgroup_sync || need_userns;
    if (need_sync) {
        if (pipe(sync_pipe) < 0) {
            close(stdout_pipe[0]); close(stdout_pipe[1]);
            close(stderr_pipe[0]); close(stderr_pipe[1]);
            throw CellCreateError(cell_id,
                "sync pipe() failed: " + std::string(strerror(errno)));
        }
    }

    // 创建隔离子进程
    auto child_lambda = [&]() {
        // 关闭管道读端
        close(stdout_pipe[0]);
        close(stderr_pipe[0]);

        // 如果需要 uid/gid 映射或 cgroup 同步，等待父进程完成设置
        if (need_sync) {
            close(sync_pipe[1]); // 关闭写端
            char buf;
            // 阻塞读：父进程写入一个字节表示 cgroup 就绪
            read(sync_pipe[0], &buf, 1);
            close(sync_pipe[0]);
        }

        return child_entry(cell_id, config, rootfs_path, command, args,
                           stdout_pipe[1], stderr_pipe[1]);
    };

    pid_t child = -1;
    try {
        child = NamespaceManager::create_isolated_process(
            child_lambda, clone_flags);
    } catch (const CellCreateError& e) {
        // Rootless 降级：如果 CLONE_NEWUSER clone 失败，去掉用户命名空间重试
        if (need_userns) {
            CELL_LOG_WARN("CLONE_NEWUSER failed (%s), "
                          "falling back to IsolationLevel::None",
                          e.what());
            clone_flags = SIGCHLD; // None 模式
            need_userns = false;
            // 如果有 sync_pipe 且不再需要它（无 cgroup 也无 userns）
            if (!need_cgroup_sync) {
                need_sync = false;
                if (sync_pipe[0] >= 0) {
                    close(sync_pipe[0]);
                    close(sync_pipe[1]);
                    sync_pipe[0] = sync_pipe[1] = -1;
                }
            }
            child = NamespaceManager::create_isolated_process(
                child_lambda, clone_flags);
        } else {
            throw; // 非 rootless 错误，继续抛出
        }
    }

    // 父进程：关闭管道写端
    close(stdout_pipe[1]);
    close(stderr_pipe[1]);

    // cgroup + rootless：设置资源限制 + uid/gid 映射 + 将子进程加入
    if (need_sync) {
        close(sync_pipe[0]); // 父进程关闭读端

        // Rootless: 写入 uid/gid 映射（必须在 cgroup attach 之前）
        if (need_userns) {
            IdMap uid_map = config.get_uid_map();
            IdMap gid_map = config.get_gid_map();
            // 默认映射：当前 uid/gid → 0（容器内 root）
            if (uid_map.range == 1 && uid_map.host_id == 0 &&
                uid_map.container_id == 0) {
                uid_map.host_id = getuid();
            }
            if (gid_map.range == 1 && gid_map.host_id == 0 &&
                gid_map.container_id == 0) {
                gid_map.host_id = getgid();
            }
            NamespaceManager::write_id_maps(child, uid_map, gid_map);
        }

        if (need_cgroup_sync) {
            if (reuse_cgroup) {
                // 池化复用：cgroup 目录已存在且 limits 已设置，仅 reset + attach
                cgroup->reset(cell_id);
            } else {
                cgroup->create(cell_id);
                cgroup->set_limits(cell_id, config.get_resources());
            }
            cgroup->attach_process(cell_id, child);
        }

        // 通知子进程：uid/gid 映射 + cgroup 就绪，可以开始执行
        char go = 'G';
        write(sync_pipe[1], &go, 1);
        close(sync_pipe[1]);
    }

    // 父进程侧隔离设置（如网络 veth pair）
    strategy->setup_parent(cell_id, child, config);

    // 等待子进程完成
    auto result =
        wait_for_child(child, timeout, stdout_pipe[0], stderr_pipe[0],
                       cgroup, cell_id);

    // cgroup 清理（如果创建了的话）
    if (need_cgroup_sync) {
        if (!reuse_cgroup) {
            try {
                cgroup->destroy(cell_id);
            } catch (...) {
                CELL_LOG_WARN("cgroup cleanup failed for %s",
                              cell_id.c_str());
            }
        }
        // reuse_cgroup=true 时不 destroy，下次 exec 时 reset 即可
    }

    // 策略清理（如网络 veth pair）
    strategy->cleanup(cell_id);

    return result;
}

} // namespace cell::detail
