/* MSF Detect Crop Sink
 * Copyright (C) 2025 MSF Project
 */

#ifndef __DETECT_CROP_SINK_HPP__
#define __DETECT_CROP_SINK_HPP__

#include <gst/gst.h>
#include <gst/base/gstbasesink.h>

G_BEGIN_DECLS

#define GST_TYPE_DETECT_CROP_SINK (detect_crop_sink_get_type())
G_DECLARE_FINAL_TYPE(DetectCropSink, detect_crop_sink, GST, DETECT_CROP_SINK,
                     GstBaseSink)

struct _DetectCropSink {
    GstBaseSink parent;
};

G_END_DECLS

#endif /* __DETECT_CROP_SINK_HPP__ */
