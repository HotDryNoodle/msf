/* MSF Class File Sink
 * Copyright (C) 2025 MSF Project
 */

#ifndef __CLASS_FILE_SINK_HPP__
#define __CLASS_FILE_SINK_HPP__

#include <gst/gst.h>
#include <gst/base/gstbasesink.h>

G_BEGIN_DECLS

#define GST_TYPE_CLASS_FILE_SINK (class_file_sink_get_type())
G_DECLARE_FINAL_TYPE(ClassFileSink, class_file_sink, GST, CLASS_FILE_SINK, GstBaseSink)

struct _ClassFileSink {
    GstBaseSink parent;
    /* Private data hidden */
};

G_END_DECLS

#endif /* __CLASS_FILE_SINK_HPP__ */

