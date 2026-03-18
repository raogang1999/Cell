/// @file log.hpp
/// @brief Cell 内部日志系统 — 轻量、可替换、零外部依赖
#pragma once

#include <cstdio>
#include <functional>
#include <string_view>

namespace cell::detail {

enum class LogLevel { Debug, Info, Warn, Error };

/// 日志回调签名：level、文件名、行号、消息
using LogCallback =
    std::function<void(LogLevel, const char*, int, std::string_view)>;

/// 设置自定义日志回调（nullptr = 回退到 stderr 默认输出）
void set_log_callback(LogCallback cb);

/// 设置最低日志级别（低于此级别的不输出，默认 Info）
void set_log_level(LogLevel min_level);

/// 内部使用：输出日志
void log_impl(LogLevel level, const char* file, int line, const char* fmt,
              ...);

} // namespace cell::detail

// ---- 便捷宏 ----
#define CELL_LOG_DEBUG(fmt, ...)                                       \
    ::cell::detail::log_impl(::cell::detail::LogLevel::Debug,         \
                             __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define CELL_LOG_INFO(fmt, ...)                                       \
    ::cell::detail::log_impl(::cell::detail::LogLevel::Info,          \
                             __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define CELL_LOG_WARN(fmt, ...)                                       \
    ::cell::detail::log_impl(::cell::detail::LogLevel::Warn,          \
                             __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define CELL_LOG_ERROR(fmt, ...)                                      \
    ::cell::detail::log_impl(::cell::detail::LogLevel::Error,         \
                             __FILE__, __LINE__, fmt, ##__VA_ARGS__)
