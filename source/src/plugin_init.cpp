/* MSF Source Plugin Initialization
 * Copyright (C) 2025 MSF Project
 */

#include <gst/gst.h>
#include "img_scan_src.hpp"
#include "format_factory.hpp"
#include "../public/logger/msf_logger.hpp"
#include "../public/logger/gst_log_bridge.hpp"
#include <cstdlib>

static gboolean plugin_init(GstPlugin *plugin) {
    gboolean ret = TRUE;

    // 确保 GstLogBridge 已安装（如果环境变量允许）
    if (!msf::log::GstLogBridge::IsInstalled()) {
        const char* bridge_env = std::getenv("MSF_GST_BRIDGE");
        bool should_install = true;
        
        if (bridge_env && std::string(bridge_env) == "0") {
            should_install = false;
        }
        
        if (should_install) {
            msf::log::GstLogBridge::Install();
            MSF_INFO("GStreamer log bridge installed in msfsrc plugin");
        }
    }

    // Auto-register all format source elements from FormatFactory
    auto& factory = msf::FormatFactory::GetInstance();
    ret = factory.RegisterAllGstElements(plugin);
    
    if (!ret) {
        GST_ERROR("Failed to register format source elements");
        return FALSE;
    }
    
    // Register ImgScanSrc
    ret &= gst_element_register(plugin, "ImgScanSrc", GST_RANK_NONE, GST_TYPE_IMG_SCAN_SRC);
    
    // Log registered format elements
    auto element_infos = factory.GetGstElementInfos();
    GST_INFO("Registered %zu format source elements:", element_infos.size());
    for (const auto& info : element_infos) {
        GST_INFO("  - %s (%s)", info.element_name.c_str(), info.long_name.c_str());
    }

    return ret;
}

GST_PLUGIN_DEFINE(
    GST_VERSION_MAJOR,
    GST_VERSION_MINOR,
    msfsrc,
    "MSF Source Elements",
    plugin_init,
    "1.0",
    "LGPL",
    "MSF",
    "https://github.com/msf-project"
)

