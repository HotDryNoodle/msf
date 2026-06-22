/* MSF MetaChecker Sink - Meta Information Checker and Logger
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef __META_CHECKER_SINK_HPP__
#define __META_CHECKER_SINK_HPP__

#include <gst/gst.h>
#include <gst/base/gstbasesink.h>
#include <gst/video/video.h>
#include <stdio.h>

G_BEGIN_DECLS

#define GST_TYPE_META_CHECKER_SINK (meta_checker_sink_get_type())
G_DECLARE_FINAL_TYPE(MetaCheckerSink, meta_checker_sink, MSF, META_CHECKER_SINK, GstBaseSink)

struct _MetaCheckerSink {
    GstBaseSink parent;
    
    /* Properties */
    gchar *output_file;         /* 输出文件路径 */
    gboolean append_mode;       /* 追加模式 */
    
    /* Runtime state */
    FILE *file;                 /* 文件句柄 */
    guint64 frame_count;        /* 帧计数器 */
    gboolean is_started;        /* 是否已启动 */
};

G_END_DECLS

#endif /* __META_CHECKER_SINK_HPP__ */

