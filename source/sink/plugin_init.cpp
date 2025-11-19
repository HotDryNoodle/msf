/* MSF Sink Plugin Initialization
 * Copyright (C) 2025 MSF Project
 */

#include "meta_checker_sink.hpp"
#include <gst/gst.h>

/* Plugin initialization */
static gboolean plugin_init(GstPlugin *plugin) {
    /* Register meta checker sink */
    if (!gst_element_register(plugin, "metacheckersink", GST_RANK_NONE,
                              GST_TYPE_META_CHECKER_SINK)) {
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

