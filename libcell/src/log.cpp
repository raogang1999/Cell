#include "log.hpp"

#include <array>
#include <cstdarg>
#include <cstdio>
#include <mutex>

namespace cell::detail {

static LogCallback g_callback = nullptr;
static LogLevel g_min_level = LogLevel::Info;
static std::mutex g_log_mutex;

void set_log_callback(LogCallback cb) {
    std::lock_guard lock(g_log_mutex);
    g_callback = std::move(cb);
}

void set_log_level(LogLevel min_level) { g_min_level = min_level; }

void log_impl(LogLevel level, const char* file, int line, const char* fmt,
              ...) {
    if (level < g_min_level) return;

    std::array<char, 1024> buf{};
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf.data(), buf.size(), fmt, args);
    va_end(args);

    std::lock_guard lock(g_log_mutex);
    if (g_callback) {
        g_callback(level, file, line, buf.data());
    } else {
        static constexpr const char* tags[] = {"DBG", "INF", "WRN", "ERR"};
        fprintf(stderr, "[cell:%s] %s:%d  %s\n",
                tags[static_cast<int>(level)], file, line, buf.data());
    }
}

} // namespace cell::detail
