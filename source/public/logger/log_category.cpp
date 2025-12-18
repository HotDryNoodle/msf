/* MSF Logger - Log Category Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "log_category.hpp"
#include <algorithm>
#include <cctype>

namespace msf {
namespace log {

LogCategory::LogCategory(const std::string& name, const std::string& description,
                         LogLevel level)
    : name_(name)
    , description_(description)
    , level_(level)
    , enabled_(true)
    , initialized_(true) {
}

void LogCategory::Initialize(const std::string& name, const std::string& description,
                             LogLevel level) {
    if (initialized_.load(std::memory_order_relaxed)) {
        return;  // 已初始化，忽略
    }
    name_ = name;
    description_ = description;
    level_.store(level, std::memory_order_relaxed);
    enabled_.store(true, std::memory_order_relaxed);
    initialized_.store(true, std::memory_order_release);
}

const char* LogLevelToString(LogLevel level) {
    switch (level) {
        case LogLevel::Trace:   return "TRACE";
        case LogLevel::Debug:   return "DEBUG";
        case LogLevel::Info:    return "INFO";
        case LogLevel::Warning: return "WARNING";
        case LogLevel::Error:   return "ERROR";
        case LogLevel::Fatal:   return "FATAL";
        case LogLevel::Off:     return "OFF";
        default:                return "UNKNOWN";
    }
}

LogLevel StringToLogLevel(const std::string& str) {
    std::string upper = str;
    std::transform(upper.begin(), upper.end(), upper.begin(),
                   [](unsigned char c) { return std::toupper(c); });
    
    if (upper == "TRACE")   return LogLevel::Trace;
    if (upper == "DEBUG")   return LogLevel::Debug;
    if (upper == "INFO")    return LogLevel::Info;
    if (upper == "WARNING") return LogLevel::Warning;
    if (upper == "WARN")    return LogLevel::Warning;
    if (upper == "ERROR")   return LogLevel::Error;
    if (upper == "FATAL")   return LogLevel::Fatal;
    if (upper == "OFF")     return LogLevel::Off;
    
    // 默认返回 Info
    return LogLevel::Info;
}

} // namespace log
} // namespace msf
