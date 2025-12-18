/* MSF Logger - Log Category Registry Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "log_category_registry.hpp"

namespace msf {
namespace log {

LogCategoryRegistry& LogCategoryRegistry::GetInstance() {
    static LogCategoryRegistry instance;
    return instance;
}

void LogCategoryRegistry::Register(LogCategory* category) {
    if (!category || !category->IsInitialized()) {
        return;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    categories_[category->GetName()] = category;
}

void LogCategoryRegistry::Unregister(LogCategory* category) {
    if (!category) {
        return;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    auto it = categories_.find(category->GetName());
    if (it != categories_.end() && it->second == category) {
        categories_.erase(it);
    }
}

LogCategory* LogCategoryRegistry::Find(const std::string& name) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = categories_.find(name);
    return (it != categories_.end()) ? it->second : nullptr;
}

std::vector<LogCategory*> LogCategoryRegistry::GetAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<LogCategory*> result;
    result.reserve(categories_.size());
    for (const auto& pair : categories_) {
        result.push_back(pair.second);
    }
    return result;
}

size_t LogCategoryRegistry::GetCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return categories_.size();
}

void LogCategoryRegistry::SetLevelForAll(LogLevel level) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& pair : categories_) {
        pair.second->SetLevel(level);
    }
}

void LogCategoryRegistry::SetLevelByName(const std::string& name, LogLevel level) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    // 如果没有通配符，直接查找
    if (name.find('*') == std::string::npos) {
        auto it = categories_.find(name);
        if (it != categories_.end()) {
            it->second->SetLevel(level);
        }
        return;
    }
    
    // 有通配符，遍历匹配
    for (auto& pair : categories_) {
        if (MatchPattern(pair.first, name)) {
            pair.second->SetLevel(level);
        }
    }
}

void LogCategoryRegistry::SetEnabledForAll(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& pair : categories_) {
        pair.second->SetEnabled(enabled);
    }
}

bool LogCategoryRegistry::MatchPattern(const std::string& name, const std::string& pattern) const {
    // 简单的通配符匹配实现
    // 支持前缀匹配 "abc*" 和后缀匹配 "*abc"
    
    if (pattern.empty()) {
        return name.empty();
    }
    
    if (pattern == "*") {
        return true;
    }
    
    // 前缀匹配: "abc*"
    if (pattern.back() == '*') {
        std::string prefix = pattern.substr(0, pattern.size() - 1);
        return name.compare(0, prefix.size(), prefix) == 0;
    }
    
    // 后缀匹配: "*abc"
    if (pattern.front() == '*') {
        std::string suffix = pattern.substr(1);
        if (name.size() < suffix.size()) {
            return false;
        }
        return name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0;
    }
    
    // 精确匹配
    return name == pattern;
}

} // namespace log
} // namespace msf
