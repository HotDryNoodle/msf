/* MSF Filter Plugin Initialization
 * Copyright (C) 2025 MSF Project
 */

#include "algorithm_factory.hpp"
#include "../public/logger/msf_logger.hpp"
#include "../public/logger/gst_log_bridge.hpp"
#include <gst/gst.h>
#include <cstdlib>

// Plugin initialization function
extern "C" {
static gboolean plugin_init(GstPlugin *plugin) {
    GST_DEBUG_CATEGORY_INIT(GST_CAT_DEFAULT, "msffilters", 0, "MSF Filter Elements");
    
    // 确保 GstLogBridge 已安装（如果环境变量允许）
    if (!msf::log::GstLogBridge::IsInstalled()) {
        // 检查环境变量
        const char* bridge_env = std::getenv("MSF_GST_BRIDGE");
        bool should_install = true;
        
        if (bridge_env && std::string(bridge_env) == "0") {
            should_install = false;
        }
        
        if (should_install) {
            msf::log::GstLogBridge::Install();
            MSF_INFO("GStreamer log bridge installed in msffilters plugin");
        }
    }
    
    // Initialize the algorithm factory (this will trigger static registrations)
    msf::AlgorithmFactory& factory = msf::AlgorithmFactory::GetInstance();
    
    GST_INFO("Algorithm factory initialized with %zu registered types",
             factory.GetRegistrationCount());
    
    // Log registered algorithms
    auto types = factory.GetRegisteredTypes();
    for (const auto& type : types) {
        GST_INFO("Registered algorithm type: %s", type.c_str());
    }
    
    // 获取并记录GStreamer元素信息
    auto element_infos = factory.GetGstElementInfos();
    GST_INFO("Found %zu GStreamer elements to register", element_infos.size());
    
    // 自动注册所有已注册的GStreamer元素
    if (!factory.RegisterAllGstElements(plugin)) {
        GST_WARNING("Some GStreamer elements failed to register, but continuing");
    }
    
    // 如果没有通过高级宏注册的GStreamer元素，则提供提示
    if (element_infos.empty()) {
        GST_INFO("No GStreamer elements registered via factory, consider using REGISTER_GST_ALGORITHM macro");
    }
    
    GST_INFO("MSF Filters plugin initialized successfully with %zu algorithm types and %zu GStreamer elements",
             factory.GetRegistrationCount(), element_infos.size());
    return TRUE;
}
}
// Plugin definition
GST_PLUGIN_DEFINE(GST_VERSION_MAJOR,
                  GST_VERSION_MINOR,
                  msffilters,
                  "MSF Filter Elements with automatic registration via AlgorithmFactory",
                  plugin_init,
                  "1.0",
                  "LGPL",
                  "MSF",
                  "http://msf-project.org/")

