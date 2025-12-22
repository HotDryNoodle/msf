/* MSF Logger - Core Logger Class
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef MSF_LOGGER_HPP
#define MSF_LOGGER_HPP

#include "../msf_export.hpp"
#include "log_category.hpp"
#include "log_category_registry.hpp"
#include "predefined_categories.hpp"

#include <spdlog/spdlog.h>
#include <spdlog/async.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/rotating_file_sink.h>

#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <atomic>

namespace msf {
namespace log {

/**
 * @brief 日志配置结构
 */
struct MSF_API LogConfig {
    size_t async_queue_size = 8192;         ///< 异步队列大小
    size_t thread_pool_size = 1;            ///< 线程池大小
    std::string pattern = "[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] [%n] %v";  ///< 日志格式

    bool console_enabled = true;            ///< 是否启用控制台输出
    bool file_enabled = false;              ///< 是否启用文件输出
    std::string file_path = "msf.log";      ///< 日志文件路径
    size_t file_max_size = 10 * 1024 * 1024; ///< 单文件最大大小 (10MB)
    size_t file_max_files = 5;              ///< 保留文件数

    LogLevel default_level = LogLevel::Info; ///< 默认日志等级
};

/**
 * @brief MSF 日志管理器（单例）
 * 
 * 基于 spdlog 的高性能异步日志系统，提供：
 * - 异步写入（非阻塞）
 * - 多目标输出（控制台、文件）
 * - 多等级日志
 * - 分类管理
 */
class MSF_API MsfLogger {
public:
    /**
     * @brief 获取单例实例
     */
    static MsfLogger& GetInstance();

    // 禁止拷贝和移动
    MsfLogger(const MsfLogger&) = delete;
    MsfLogger& operator=(const MsfLogger&) = delete;
    MsfLogger(MsfLogger&&) = delete;
    MsfLogger& operator=(MsfLogger&&) = delete;

    /**
     * @brief 初始化日志系统
     * @param config 日志配置
     * @return 是否成功
     */
    bool Initialize(const LogConfig& config = LogConfig{});

    /**
     * @brief 关闭日志系统
     */
    void Shutdown();

    /**
     * @brief 检查是否已初始化
     */
    bool IsInitialized() const { return initialized_.load(std::memory_order_acquire); }

    /**
     * @brief 检查是否应该输出日志
     * @param level 日志等级
     * @param cat 日志分类（可为 nullptr）
     */
    bool ShouldLog(LogLevel level, const LogCategory* cat) const;

    /**
     * @brief 输出日志（格式化版本）
     */
    template<typename... Args>
    void Log(LogLevel level, const LogCategory* cat,
             const char* file, int line, const char* func,
             const char* fmt, Args&&... args);

    /**
     * @brief 输出日志（字符串版本）
     */
    void LogString(LogLevel level, const LogCategory* cat,
                   const char* /*file*/, int /*line*/, const char* /*func*/,
                   const std::string& msg);

    /**
     * @brief 设置全局日志等级
     */
    void SetGlobalLevel(LogLevel level);

    /**
     * @brief 获取全局日志等级
     */
    LogLevel GetGlobalLevel() const { return global_level_.load(std::memory_order_relaxed); }

    /**
     * @brief 强制刷新日志
     */
    void Flush();

    /**
     * @brief 获取 spdlog logger（供高级使用）
     */
    std::shared_ptr<spdlog::logger> GetSpdLogger() const { return logger_; }

private:
    MsfLogger();
    ~MsfLogger();

    /**
     * @brief 使用默认配置初始化（懒惰初始化）
     */
    void InitializeDefault();

    /**
     * @brief 内部初始化实现
     */
    bool InitializeInternal(const LogConfig& config);

    /**
     * @brief 重新配置（热更新）
     */
    bool Reconfigure(const LogConfig& config);

    /**
     * @brief 将 MSF LogLevel 转换为 spdlog level
     */
    static spdlog::level::level_enum ToSpdlogLevel(LogLevel level);

    /**
     * @brief 从环境变量读取配置
     */
    void ReadEnvironmentConfig(LogConfig& config);

    std::shared_ptr<spdlog::logger> logger_;
    std::vector<spdlog::sink_ptr> sinks_;
    std::atomic<bool> initialized_{false};
    std::atomic<LogLevel> global_level_{LogLevel::Info};
    mutable std::mutex mutex_;
    LogConfig current_config_;
};

// ============================================================================
// 模板实现
// ============================================================================

template<typename... Args>
void MsfLogger::Log(LogLevel level, const LogCategory* cat,
                    const char* /*file*/, int line, const char* func,
                    const char* fmt, Args&&... args) {
    if (!ShouldLog(level, cat)) {
        return;
    }

    if (!logger_) {
        return;
    }

    std::string category_name = cat ? cat->GetName() : "MSF";

    try {
        // 格式化用户传入内容
        std::string formatted = fmt::format(fmt::runtime(fmt), std::forward<Args>(args)...);
        // 拼接源码位置信息: [line:line func] msg
        std::string formatted_full = fmt::format("[{}:{}] {}", func, line, formatted);

        // 设置 logger 名称为分类名
        logger_->set_pattern(current_config_.pattern);

        // 临时创建带分类名的 logger 进行输出
        auto temp_logger = logger_->clone(category_name);
        temp_logger->log(ToSpdlogLevel(level), "{}", formatted_full);
    } catch (const fmt::format_error& e) {
        logger_->error("Log format error: {} - original: {}", e.what(), fmt);
    }
}

} // namespace log
} // namespace msf

// ============================================================================
// 日志宏定义
// ============================================================================

/**
 * @brief 内部实现宏
 */
#define MSF_LOG_IMPL(level, cat, fmt, ...) \
    do { \
        if (msf::log::MsfLogger::GetInstance().ShouldLog(level, cat)) { \
            msf::log::MsfLogger::GetInstance().Log( \
                level, cat, __FILE__, __LINE__, __func__, \
                fmt, ##__VA_ARGS__); \
        } \
    } while(0)

/**
 * @brief 全局日志宏（无分类）
 */
#define MSF_TRACE(...)   MSF_LOG_IMPL(msf::log::LogLevel::Trace, nullptr, __VA_ARGS__)
#define MSF_DEBUG(...)   MSF_LOG_IMPL(msf::log::LogLevel::Debug, nullptr, __VA_ARGS__)
#define MSF_INFO(...)    MSF_LOG_IMPL(msf::log::LogLevel::Info, nullptr, __VA_ARGS__)
#define MSF_WARNING(...) MSF_LOG_IMPL(msf::log::LogLevel::Warning, nullptr, __VA_ARGS__)
#define MSF_ERROR(...)   MSF_LOG_IMPL(msf::log::LogLevel::Error, nullptr, __VA_ARGS__)
#define MSF_FATAL(...)   MSF_LOG_IMPL(msf::log::LogLevel::Fatal, nullptr, __VA_ARGS__)

/**
 * @brief 带分类的日志宏
 */
#define MSF_CAT_TRACE(cat, ...)   MSF_LOG_IMPL(msf::log::LogLevel::Trace, &(cat), __VA_ARGS__)
#define MSF_CAT_DEBUG(cat, ...)   MSF_LOG_IMPL(msf::log::LogLevel::Debug, &(cat), __VA_ARGS__)
#define MSF_CAT_INFO(cat, ...)    MSF_LOG_IMPL(msf::log::LogLevel::Info, &(cat), __VA_ARGS__)
#define MSF_CAT_WARNING(cat, ...) MSF_LOG_IMPL(msf::log::LogLevel::Warning, &(cat), __VA_ARGS__)
#define MSF_CAT_ERROR(cat, ...)   MSF_LOG_IMPL(msf::log::LogLevel::Error, &(cat), __VA_ARGS__)
#define MSF_CAT_FATAL(cat, ...)   MSF_LOG_IMPL(msf::log::LogLevel::Fatal, &(cat), __VA_ARGS__)

/**
 * @brief 预定义分类的便捷宏（Filter / Source / Sink）
 */
#define FILTER_TRACE(...)   MSF_LOG_IMPL(msf::log::LogLevel::Trace, msf::log::GetFilterCategory(), __VA_ARGS__)
#define FILTER_DEBUG(...)   MSF_LOG_IMPL(msf::log::LogLevel::Debug, msf::log::GetFilterCategory(), __VA_ARGS__)
#define FILTER_INFO(...)    MSF_LOG_IMPL(msf::log::LogLevel::Info, msf::log::GetFilterCategory(), __VA_ARGS__)
#define FILTER_WARNING(...) MSF_LOG_IMPL(msf::log::LogLevel::Warning, msf::log::GetFilterCategory(), __VA_ARGS__)
#define FILTER_ERROR(...)   MSF_LOG_IMPL(msf::log::LogLevel::Error, msf::log::GetFilterCategory(), __VA_ARGS__)
#define FILTER_FATAL(...)   MSF_LOG_IMPL(msf::log::LogLevel::Fatal, msf::log::GetFilterCategory(), __VA_ARGS__)

#define SRC_TRACE(...)   MSF_LOG_IMPL(msf::log::LogLevel::Trace, msf::log::GetSrcCategory(), __VA_ARGS__)
#define SRC_DEBUG(...)   MSF_LOG_IMPL(msf::log::LogLevel::Debug, msf::log::GetSrcCategory(), __VA_ARGS__)
#define SRC_INFO(...)    MSF_LOG_IMPL(msf::log::LogLevel::Info, msf::log::GetSrcCategory(), __VA_ARGS__)
#define SRC_WARNING(...) MSF_LOG_IMPL(msf::log::LogLevel::Warning, msf::log::GetSrcCategory(), __VA_ARGS__)
#define SRC_ERROR(...)   MSF_LOG_IMPL(msf::log::LogLevel::Error, msf::log::GetSrcCategory(), __VA_ARGS__)
#define SRC_FATAL(...)   MSF_LOG_IMPL(msf::log::LogLevel::Fatal, msf::log::GetSrcCategory(), __VA_ARGS__)

#define SINK_TRACE(...)   MSF_LOG_IMPL(msf::log::LogLevel::Trace, msf::log::GetSinkCategory(), __VA_ARGS__)
#define SINK_DEBUG(...)   MSF_LOG_IMPL(msf::log::LogLevel::Debug, msf::log::GetSinkCategory(), __VA_ARGS__)
#define SINK_INFO(...)    MSF_LOG_IMPL(msf::log::LogLevel::Info, msf::log::GetSinkCategory(), __VA_ARGS__)
#define SINK_WARNING(...) MSF_LOG_IMPL(msf::log::LogLevel::Warning, msf::log::GetSinkCategory(), __VA_ARGS__)
#define SINK_ERROR(...)   MSF_LOG_IMPL(msf::log::LogLevel::Error, msf::log::GetSinkCategory(), __VA_ARGS__)
#define SINK_FATAL(...)   MSF_LOG_IMPL(msf::log::LogLevel::Fatal, msf::log::GetSinkCategory(), __VA_ARGS__)

// ============================================================================
// 便捷初始化函数
// ============================================================================

namespace msf {
namespace log {

/**
 * @brief 初始化 MSF Logger 系统（便捷函数）
 * @param config 日志配置
 * @param install_gst_bridge 是否安装 GStreamer 日志桥接
 * @return 初始化是否成功
 */
MSF_API bool MsfLoggerInit(const LogConfig& config = LogConfig{},
                           bool install_gst_bridge = false);

/**
 * @brief 关闭 MSF Logger 系统（便捷函数）
 */
MSF_API void MsfLoggerShutdown();

} // namespace log
} // namespace msf

#endif // MSF_LOGGER_HPP
