/* MSF Source Plugin Initialization
 * Copyright (C) 2025 MSF Project
 */

#include <gst/gst.h>
#include "bin_file_src.h"
#include "img_scan_src.hpp"

static gboolean plugin_init(GstPlugin *plugin) {
    gboolean ret = TRUE;

    // Register BinSrc (formerly msfsrc)
    // ret &= gst_element_register(plugin, "BinSrc", GST_RANK_NONE, GST_TYPE_BIN_FILE_SRC);
    
    // Register ImgScanSrc
    ret &= gst_element_register(plugin, "ImgScanSrc", GST_RANK_NONE, GST_TYPE_IMG_SCAN_SRC);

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

