/* MSF Logger - Core Logger Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "msf_logger.hpp"
#include "gst_log_bridge.hpp"

#include <spdlog/async.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/rotating_file_sink.h>

#include <cstdlib>

namespace msf {
namespace log {

MsfLogger::MsfLogger() {
    // 懒惰初始化：使用默认配置
    InitializeDefault();
}

MsfLogger::~MsfLogger() {
    Shutdown();
}

MsfLogger& MsfLogger::GetInstance() {
    static MsfLogger instance;
    return instance;
}

void MsfLogger::InitializeDefault() {
    if (initialized_.load(std::memory_order_acquire)) {
        return;
    }

    LogConfig config;
    
    // 从环境变量读取配置
    ReadEnvironmentConfig(config);
    
    InitializeInternal(config);
}

void MsfLogger::ReadEnvironmentConfig(LogConfig& config) {
    // MSF_LOG_LEVEL
    if (const char* level = std::getenv("MSF_LOG_LEVEL")) {
        config.default_level = StringToLogLevel(level);
    }
    
    // MSF_LOG_FILE
    if (const char* file = std::getenv("MSF_LOG_FILE")) {
        config.file_enabled = true;
        config.file_path = file;
    }
    
    // MSF_LOG_PATTERN
    if (const char* pattern = std::getenv("MSF_LOG_PATTERN")) {
        config.pattern = pattern;
    }
    
    // MSF_LOG_CONSOLE (0 = disabled)
    if (const char* console = std::getenv("MSF_LOG_CONSOLE")) {
        config.console_enabled = (std::string(console) != "0");
    }
}

bool MsfLogger::Initialize(const LogConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (initialized_.load(std::memory_order_relaxed)) {
        // 已初始化，尝试重新配置
        return Reconfigure(config);
    }
    
    return InitializeInternal(config);
}

bool MsfLogger::InitializeInternal(const LogConfig& config) {
    try {
        // 初始化 spdlog 线程池
        spdlog::init_thread_pool(config.async_queue_size, config.thread_pool_size);
        
        // 创建 sinks
        sinks_.clear();
        
        // 控制台 sink
        if (config.console_enabled) {
            auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
            console_sink->set_level(ToSpdlogLevel(config.default_level));
            sinks_.push_back(console_sink);
        }
        
        // 文件 sink
        if (config.file_enabled && !config.file_path.empty()) {
            auto file_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
                config.file_path,
                config.file_max_size,
                config.file_max_files
            );
            file_sink->set_level(ToSpdlogLevel(config.default_level));
            sinks_.push_back(file_sink);
        }
        
        // 如果没有任何 sink，添加一个控制台 sink
        if (sinks_.empty()) {
            auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
            console_sink->set_level(ToSpdlogLevel(config.default_level));
            sinks_.push_back(console_sink);
        }
        
        // 创建异步 logger
        logger_ = std::make_shared<spdlog::async_logger>(
            "MSF",
            sinks_.begin(), sinks_.end(),
            spdlog::thread_pool(),
            spdlog::async_overflow_policy::block
        );
        
        logger_->set_level(ToSpdlogLevel(config.default_level));
        logger_->set_pattern(config.pattern);
        
        // 注册为默认 logger
        spdlog::set_default_logger(logger_);
        
        // 保存配置
        current_config_ = config;
        global_level_.store(config.default_level, std::memory_order_relaxed);
        initialized_.store(true, std::memory_order_release);
        
        return true;
    } catch (const spdlog::spdlog_ex& ex) {
        // spdlog 初始化失败
        fprintf(stderr, "MsfLogger initialization failed: %s\n", ex.what());
        return false;
    }
}

bool MsfLogger::Reconfigure(const LogConfig& config) {
    // 简单实现：关闭后重新初始化
    // 注意：这会丢失队列中未写入的日志
    
    if (logger_) {
        logger_->flush();
    }
    
    sinks_.clear();
    logger_.reset();
    initialized_.store(false, std::memory_order_release);
    
    return InitializeInternal(config);
}

void MsfLogger::Shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!initialized_.load(std::memory_order_relaxed)) {
        return;
    }
    
    // 刷新所有日志
    if (logger_) {
        logger_->flush();
    }
    
    // 关闭 spdlog
    spdlog::shutdown();
    
    sinks_.clear();
    logger_.reset();
    initialized_.store(false, std::memory_order_release);
}

bool MsfLogger::ShouldLog(LogLevel level, const LogCategory* cat) const {
    // 检查全局等级
    if (static_cast<int>(level) < static_cast<int>(global_level_.load(std::memory_order_relaxed))) {
        return false;
    }
    
    // 检查分类等级
    if (cat && !cat->ShouldLog(level)) {
        return false;
    }
    
    return true;
}

void MsfLogger::LogString(LogLevel level, const LogCategory* cat,
                          const char* /*file*/, int /*line*/, const char* /*func*/,
                          const std::string& msg) {
    if (!ShouldLog(level, cat)) {
        return;
    }
    
    if (!logger_) {
        return;
    }
    
    std::string category_name = cat ? cat->GetName() : "MSF";
    
    // 临时创建带分类名的 logger 进行输出
    auto temp_logger = logger_->clone(category_name);
    temp_logger->log(ToSpdlogLevel(level), "{}", msg);
}

void MsfLogger::SetGlobalLevel(LogLevel level) {
    global_level_.store(level, std::memory_order_relaxed);
    
    if (logger_) {
        logger_->set_level(ToSpdlogLevel(level));
    }
    
    // 更新所有 sink 的等级
    for (auto& sink : sinks_) {
        sink->set_level(ToSpdlogLevel(level));
    }
}

void MsfLogger::Flush() {
    if (logger_) {
        logger_->flush();
    }
}

spdlog::level::level_enum MsfLogger::ToSpdlogLevel(LogLevel level) {
    switch (level) {
        case LogLevel::Trace:   return spdlog::level::trace;
        case LogLevel::Debug:   return spdlog::level::debug;
        case LogLevel::Info:    return spdlog::level::info;
        case LogLevel::Warning: return spdlog::level::warn;
        case LogLevel::Error:   return spdlog::level::err;
        case LogLevel::Fatal:   return spdlog::level::critical;
        case LogLevel::Off:     return spdlog::level::off;
        default:                return spdlog::level::info;
    }
}

// ============================================================================
// 便捷初始化函数实现
// ============================================================================

bool MsfLoggerInit(const LogConfig& config, bool install_gst_bridge) {
    if (!MsfLogger::GetInstance().Initialize(config)) {
        return false;
    }
    
    if (install_gst_bridge) {
        GstLogBridge::Install();
    }
    
    return true;
}

void MsfLoggerShutdown() {
    GstLogBridge::Uninstall();
    MsfLogger::GetInstance().Shutdown();
}

} // namespace log
} // namespace msf
