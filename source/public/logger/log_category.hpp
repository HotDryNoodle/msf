/* MSF Logger - Log Category
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef MSF_LOG_CATEGORY_HPP
#define MSF_LOG_CATEGORY_HPP

#include "../msf_export.hpp"
#include <string>
#include <atomic>

namespace msf {
namespace log {

/**
 * @brief 日志等级枚举
 */
enum class LogLevel : int {
    Trace = 0,    ///< 最详细的跟踪信息
    Debug = 1,    ///< 调试信息
    Info = 2,     ///< 一般信息
    Warning = 3,  ///< 警告信息
    Error = 4,    ///< 错误信息
    Fatal = 5,    ///< 致命错误
    Off = 6       ///< 关闭日志
};

/**
 * @brief 日志分类类
 * 
 * 类似 GStreamer 的 GST_DEBUG_CATEGORY，为各模块提供独立的日志分类。
 * 每个分类有独立的名称、描述和日志等级。
 */
class MSF_API LogCategory {
public:
    /**
     * @brief 默认构造函数
     */
    LogCategory() = default;

    /**
     * @brief 构造函数
     * @param name 分类名称
     * @param description 分类描述
     * @param level 初始日志等级
     */
    LogCategory(const std::string& name, const std::string& description,
                LogLevel level = LogLevel::Debug);

    /**
     * @brief 延迟初始化（供宏使用）
     * @param name 分类名称
     * @param description 分类描述
     * @param level 初始日志等级
     */
    void Initialize(const std::string& name, const std::string& description,
                    LogLevel level = LogLevel::Debug);

    /**
     * @brief 获取分类名称
     */
    const std::string& GetName() const { return name_; }

    /**
     * @brief 获取分类描述
     */
    const std::string& GetDescription() const { return description_; }

    /**
     * @brief 获取当前日志等级
     */
    LogLevel GetLevel() const { return level_.load(std::memory_order_relaxed); }

    /**
     * @brief 检查分类是否启用
     */
    bool IsEnabled() const { return enabled_.load(std::memory_order_relaxed); }

    /**
     * @brief 检查是否已初始化
     */
    bool IsInitialized() const { return initialized_.load(std::memory_order_relaxed); }

    /**
     * @brief 设置日志等级
     */
    void SetLevel(LogLevel level) { level_.store(level, std::memory_order_relaxed); }

    /**
     * @brief 设置是否启用
     */
    void SetEnabled(bool enabled) { enabled_.store(enabled, std::memory_order_relaxed); }

    /**
     * @brief 检查给定等级是否应该输出日志
     */
    bool ShouldLog(LogLevel level) const {
        return enabled_.load(std::memory_order_relaxed) &&
               static_cast<int>(level) >= static_cast<int>(level_.load(std::memory_order_relaxed));
    }

private:
    std::string name_;
    std::string description_;
    std::atomic<LogLevel> level_{LogLevel::Debug};
    std::atomic<bool> enabled_{true};
    std::atomic<bool> initialized_{false};
};

/**
 * @brief 日志等级转字符串
 */
MSF_API const char* LogLevelToString(LogLevel level);

/**
 * @brief 字符串转日志等级
 */
MSF_API LogLevel StringToLogLevel(const std::string& str);

} // namespace log
} // namespace msf

// ============================================================================
// 日志分类宏定义
// ============================================================================

/**
 * @brief 静态分类定义（文件内部使用，static linkage）
 */
#define MSF_LOG_CATEGORY_STATIC(var_name) \
    static msf::log::LogCategory var_name

/**
 * @brief 全局分类定义（跨文件使用）
 */
#define MSF_LOG_CATEGORY_DEFINE(var_name) \
    msf::log::LogCategory var_name

/**
 * @brief 外部分类声明
 */
#define MSF_LOG_CATEGORY_EXTERN(var_name) \
    extern msf::log::LogCategory var_name

/**
 * @brief 分类初始化 - 设置名称、描述并注册到全局注册表
 */
#define MSF_LOG_CATEGORY_INIT(var_name, name_str, description) \
    do { \
        (var_name).Initialize(name_str, description, msf::log::LogLevel::Debug); \
        msf::log::LogCategoryRegistry::GetInstance().Register(&(var_name)); \
    } while(0)

#endif // MSF_LOG_CATEGORY_HPP
