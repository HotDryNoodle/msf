/* MSF Logger - Log Category Registry
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef MSF_LOG_CATEGORY_REGISTRY_HPP
#define MSF_LOG_CATEGORY_REGISTRY_HPP

#include "../msf_export.hpp"
#include "log_category.hpp"
#include <unordered_map>
#include <vector>
#include <mutex>
#include <string>

namespace msf {
namespace log {

/**
 * @brief 日志分类注册表（单例）
 * 
 * 管理所有已注册的 LogCategory 实例，提供按名称查询、
 * 批量设置等级等功能。
 */
class MSF_API LogCategoryRegistry {
public:
    /**
     * @brief 获取单例实例
     */
    static LogCategoryRegistry& GetInstance();

    // 禁止拷贝和移动
    LogCategoryRegistry(const LogCategoryRegistry&) = delete;
    LogCategoryRegistry& operator=(const LogCategoryRegistry&) = delete;
    LogCategoryRegistry(LogCategoryRegistry&&) = delete;
    LogCategoryRegistry& operator=(LogCategoryRegistry&&) = delete;

    /**
     * @brief 注册日志分类
     * @param category 分类指针（生命周期由调用者管理）
     */
    void Register(LogCategory* category);

    /**
     * @brief 取消注册日志分类
     * @param category 分类指针
     */
    void Unregister(LogCategory* category);

    /**
     * @brief 按名称查找分类
     * @param name 分类名称
     * @return 分类指针，未找到返回 nullptr
     */
    LogCategory* Find(const std::string& name);

    /**
     * @brief 获取所有已注册的分类
     */
    std::vector<LogCategory*> GetAll();

    /**
     * @brief 获取已注册分类数量
     */
    size_t GetCount() const;

    /**
     * @brief 为所有分类设置日志等级
     * @param level 日志等级
     */
    void SetLevelForAll(LogLevel level);

    /**
     * @brief 为指定名称的分类设置日志等级
     * @param name 分类名称（支持通配符 '*'）
     * @param level 日志等级
     */
    void SetLevelByName(const std::string& name, LogLevel level);

    /**
     * @brief 启用/禁用所有分类
     */
    void SetEnabledForAll(bool enabled);

private:
    LogCategoryRegistry() = default;
    ~LogCategoryRegistry() = default;

    /**
     * @brief 检查名称是否匹配模式（支持 '*' 通配符）
     */
    bool MatchPattern(const std::string& name, const std::string& pattern) const;

    mutable std::mutex mutex_;
    std::unordered_map<std::string, LogCategory*> categories_;
};

} // namespace log
} // namespace msf

#endif // MSF_LOG_CATEGORY_REGISTRY_HPP
