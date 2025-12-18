/* MSF Logger - GStreamer Log Bridge
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef MSF_GST_LOG_BRIDGE_HPP
#define MSF_GST_LOG_BRIDGE_HPP

#include "../msf_export.hpp"
#include "log_category.hpp"

#include <gst/gst.h>
#include <atomic>

namespace msf {
namespace log {

/**
 * @brief GStreamer 日志桥接器
 * 
 * 拦截 GStreamer 的日志输出，将其重定向到 MSF Logger 系统。
 * 使用 gst_debug_add_log_function() API 注册自定义日志处理函数。
 */
class MSF_API GstLogBridge {
public:
    /**
     * @brief 安装日志桥接
     * 
     * 注册自定义日志处理函数，并可选择移除 GStreamer 默认处理器。
     * 必须在 gst_init() 之后调用。
     * 
     * @param remove_default 是否移除 GStreamer 默认日志处理器
     */
    static void Install(bool remove_default = true);

    /**
     * @brief 卸载日志桥接
     */
    static void Uninstall();

    /**
     * @brief 检查是否已安装
     */
    static bool IsInstalled();

    /**
     * @brief 启用/禁用桥接
     */
    static void SetEnabled(bool enabled);

    /**
     * @brief 检查是否启用
     */
    static bool IsEnabled();

    /**
     * @brief 设置 GStreamer 日志的最小等级过滤
     * 
     * 低于此等级的 GStreamer 日志将被丢弃，不会转发到 MSF Logger。
     * 这是独立于 GStreamer 自身的等级设置。
     * 
     * @param level 最小日志等级
     */
    static void SetGstMinLevel(LogLevel level);

    /**
     * @brief 获取当前最小等级
     */
    static LogLevel GetGstMinLevel();

private:
    /**
     * @brief GStreamer 日志回调函数
     */
    static void LogHandler(GstDebugCategory* category,
                           GstDebugLevel level,
                           const gchar* file,
                           const gchar* function,
                           gint line,
                           GObject* object,
                           GstDebugMessage* message,
                           gpointer user_data);

    /**
     * @brief 将 GStreamer 日志等级映射到 MSF LogLevel
     */
    static LogLevel MapGstLevel(GstDebugLevel gst_level);

    static std::atomic<bool> installed_;
    static std::atomic<bool> enabled_;
    static std::atomic<LogLevel> gst_min_level_;
};

} // namespace log
} // namespace msf

#endif // MSF_GST_LOG_BRIDGE_HPP
