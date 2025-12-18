/* MSF Logger - Auto Initialization
 * Copyright (C) 2025 MSF Project
 *
 * This file provides automatic initialization of the MSF Logger system
 * when the msfpublic shared library is loaded.
 */

#include "msf_logger.hpp"
#include "gst_log_bridge.hpp"
#include <gst/gst.h>
#include <cstdlib>
#include <cstdio>

namespace {

/**
 * @brief 库构造函数 - 在 msfpublic.so 加载时自动调用
 */
void __attribute__((constructor)) MsfLoggerAutoInit() {
    // 读取环境变量配置
    msf::log::LogConfig config;
    
    // MSF_LOG_LEVEL
    if (const char* level_env = std::getenv("MSF_LOG_LEVEL")) {
        config.default_level = msf::log::StringToLogLevel(level_env);
    }
    
    // MSF_LOG_FILE
    if (const char* file_env = std::getenv("MSF_LOG_FILE")) {
        config.file_enabled = true;
        config.file_path = file_env;
    }
    
    // MSF_LOG_PATTERN
    if (const char* pattern_env = std::getenv("MSF_LOG_PATTERN")) {
        config.pattern = pattern_env;
    }
    
    // MSF_LOG_CONSOLE (0 = disabled)
    if (const char* console_env = std::getenv("MSF_LOG_CONSOLE")) {
        config.console_enabled = (std::string(console_env) != "0");
    }
    
    // 初始化 MsfLogger
    if (!msf::log::MsfLogger::GetInstance().Initialize(config)) {
        fprintf(stderr, "[MSF] Warning: Failed to initialize MsfLogger\n");
        return;
    }
    
    // 检查是否应该安装 GstLogBridge
    bool install_bridge = false;
    
    // MSF_GST_BRIDGE 环境变量
    if (const char* bridge_env = std::getenv("MSF_GST_BRIDGE")) {
        install_bridge = (std::string(bridge_env) == "1");
    } else {
        // 默认启用桥接
        install_bridge = true;
    }
    
    if (install_bridge) {
        // 检查 GStreamer 是否已初始化
        if (gst_is_initialized()) {
            // 已初始化，直接安装
            msf::log::GstLogBridge::Install();
        } else {
            // 未初始化，设置标志，在 plugin_init 中安装
            // 这里不能直接安装，因为 gst_init() 还没被调用
            // 我们在 plugin_init 时再检查并安装
        }
    }
    
    // 输出初始化信息（使用新的 Logger）
    MSF_INFO("MSF Logger system initialized (auto-init)");
    MSF_DEBUG("  - Global level: {}", msf::log::LogLevelToString(config.default_level));
    MSF_DEBUG("  - Console output: {}", config.console_enabled ? "enabled" : "disabled");
    if (config.file_enabled) {
        MSF_DEBUG("  - File output: {} (max {}MB, {} files)", 
                  config.file_path, 
                  config.file_max_size / (1024*1024), 
                  config.file_max_files);
    }
    MSF_DEBUG("  - GStreamer bridge: {}", install_bridge ? "enabled" : "disabled");
}

/**
 * @brief 库析构函数 - 在 msfpublic.so 卸载时自动调用
 */
void __attribute__((destructor)) MsfLoggerAutoShutdown() {
    // 刷新日志
    msf::log::MsfLogger::GetInstance().Flush();
    
    // 卸载 GStreamer 桥接
    if (msf::log::GstLogBridge::IsInstalled()) {
        msf::log::GstLogBridge::Uninstall();
    }
    
    // 不调用 Shutdown()，避免与其他模块的清理冲突
    // 让单例自然析构即可
}

} // anonymous namespace
