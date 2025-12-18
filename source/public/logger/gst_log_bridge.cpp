/* MSF Logger - GStreamer Log Bridge Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "gst_log_bridge.hpp"
#include "msf_logger.hpp"

#include <string>
#include <cstdlib>

namespace msf {
namespace log {

// 静态成员初始化
std::atomic<bool> GstLogBridge::installed_{false};
std::atomic<bool> GstLogBridge::enabled_{true};
std::atomic<LogLevel> GstLogBridge::gst_min_level_{LogLevel::Debug};

void GstLogBridge::Install(bool remove_default) {
    if (installed_.load(std::memory_order_acquire)) {
        return;  // 已安装
    }

    // 检查是否应该从环境变量自动安装
    if (const char* bridge_env = std::getenv("MSF_GST_BRIDGE")) {
        if (std::string(bridge_env) == "0") {
            return;  // 环境变量禁用
        }
    }

    // 注册自定义日志处理函数
    gst_debug_add_log_function(LogHandler, nullptr, nullptr);

    // 可选：移除默认处理器以避免重复输出
    if (remove_default) {
        gst_debug_remove_log_function(gst_debug_log_default);
    }

    installed_.store(true, std::memory_order_release);
}

void GstLogBridge::Uninstall() {
    if (!installed_.load(std::memory_order_acquire)) {
        return;  // 未安装
    }

    // 移除自定义日志处理函数
    gst_debug_remove_log_function(LogHandler);

    // 恢复默认处理器
    gst_debug_add_log_function(gst_debug_log_default, nullptr, nullptr);

    installed_.store(false, std::memory_order_release);
}

bool GstLogBridge::IsInstalled() {
    return installed_.load(std::memory_order_acquire);
}

void GstLogBridge::SetEnabled(bool enabled) {
    enabled_.store(enabled, std::memory_order_relaxed);
}

bool GstLogBridge::IsEnabled() {
    return enabled_.load(std::memory_order_relaxed);
}

void GstLogBridge::SetGstMinLevel(LogLevel level) {
    gst_min_level_.store(level, std::memory_order_relaxed);
}

LogLevel GstLogBridge::GetGstMinLevel() {
    return gst_min_level_.load(std::memory_order_relaxed);
}

void GstLogBridge::LogHandler(GstDebugCategory* category,
                               GstDebugLevel gst_level,
                               const gchar* file,
                               const gchar* function,
                               gint line,
                               GObject* object,
                               GstDebugMessage* message,
                               gpointer /*user_data*/) {
    // 检查是否启用
    if (!enabled_.load(std::memory_order_relaxed)) {
        return;
    }

    // 映射日志等级
    LogLevel level = MapGstLevel(gst_level);

    // 检查最小等级过滤
    if (static_cast<int>(level) < static_cast<int>(gst_min_level_.load(std::memory_order_relaxed))) {
        return;
    }

    // 获取分类名称
    const gchar* cat_name = gst_debug_category_get_name(category);
    std::string category_name = std::string("GST:") + (cat_name ? cat_name : "unknown");

    // 获取日志消息
    const gchar* msg = gst_debug_message_get(message);
    if (!msg) {
        return;
    }

    // 构建完整消息（可选包含对象信息）
    std::string full_msg;
    if (object) {
        gchar* obj_str = gst_object_get_path_string(GST_OBJECT(object));
        if (obj_str) {
            full_msg = std::string(obj_str) + ": " + msg;
            g_free(obj_str);
        } else {
            full_msg = msg;
        }
    } else {
        full_msg = msg;
    }

    // 转发到 MsfLogger
    MsfLogger::GetInstance().LogString(level, nullptr, file, line, function, 
                                        "[" + category_name + "] " + full_msg);
}

LogLevel GstLogBridge::MapGstLevel(GstDebugLevel gst_level) {
    switch (gst_level) {
        case GST_LEVEL_NONE:
            return LogLevel::Off;
        case GST_LEVEL_ERROR:
            return LogLevel::Error;
        case GST_LEVEL_WARNING:
            return LogLevel::Warning;
        case GST_LEVEL_FIXME:
            return LogLevel::Warning;
        case GST_LEVEL_INFO:
            return LogLevel::Info;
        case GST_LEVEL_DEBUG:
            return LogLevel::Debug;
        case GST_LEVEL_LOG:
            return LogLevel::Debug;
        case GST_LEVEL_TRACE:
            return LogLevel::Trace;
        case GST_LEVEL_MEMDUMP:
            return LogLevel::Trace;
        default:
            return LogLevel::Debug;
    }
}

} // namespace log
} // namespace msf
