/* MSF Sink Plugin Initialization
 * Copyright (C) 2025 MSF Project
 */

#include "meta_checker_sink.hpp"
#include "class_file_sink.hpp"
#include "detect_crop_sink.hpp"
#include "logger/msf_logger.hpp"
#include "logger/gst_log_bridge.hpp"
#include <gst/gst.h>
#include <cstdlib>

/* Plugin initialization */
static gboolean plugin_init(GstPlugin *plugin) {
    // 确保 GstLogBridge 已安装（如果环境变量允许）
    if (!msf::log::GstLogBridge::IsInstalled()) {
        const char* bridge_env = std::getenv("MSF_GST_BRIDGE");
        bool should_install = true;
        
        if (bridge_env && std::string(bridge_env) == "0") {
            should_install = false;
        }
        
        if (should_install) {
            msf::log::GstLogBridge::Install();
            MSF_INFO("GStreamer log bridge installed in msfsinks plugin");
        }
    }
    
    /* Register meta checker sink */
    if (!gst_element_register(plugin, "MetaCheckerSink", GST_RANK_NONE,
                              GST_TYPE_META_CHECKER_SINK)) {
        return FALSE;
    }
    
    /* Register class file sink */
    if (!gst_element_register(plugin, "ClassFileSink", GST_RANK_NONE,
                              GST_TYPE_CLASS_FILE_SINK)) {
        return FALSE;
    }

    if (!gst_element_register(plugin, "DetectCropSink", GST_RANK_NONE,
                              GST_TYPE_DETECT_CROP_SINK)) {
        return FALSE;
    }
    
    return TRUE;
}

/* Plugin definition */
GST_PLUGIN_DEFINE(
    GST_VERSION_MAJOR,
    GST_VERSION_MINOR,
    msfsinks,
    "MSF Sink Elements",
    plugin_init,
    "1.0",
    "LGPL",
    "MSF",
    "https://github.com/msf-project"
)

