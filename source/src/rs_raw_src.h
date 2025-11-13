/* MSF Remote Sensing Raw Source Base Class
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef __RS_RAW_SRC_H__
#define __RS_RAW_SRC_H__

#include <gst/base/gstpushsrc.h>
#include <gst/video/gstvideometa.h>

#include "../public/msf_meta_base.h"

G_BEGIN_DECLS

#define GST_TYPE_RS_RAW_SRC (rs_raw_src_get_type())
G_DECLARE_DERIVABLE_TYPE(RsRawSrc, rs_raw_src, RS, RAW_SRC, GstPushSrc)

struct _RsRawSrcClass {
    GstPushSrcClass parent_class;

    /* Virtual methods to be implemented by subclasses */
    gboolean (*parse_header)(RsRawSrc *src);
    GstCaps *(*get_caps)(RsRawSrc *src);

    /* Optional virtual methods */
    void (*update_metadata)(RsRawSrc *src, RsImageMeta *meta);
};

/* Property IDs - to be used by subclasses */
enum {
    RS_RAW_SRC_PROP_0,
    RS_RAW_SRC_PROP_LOCATION,
    RS_RAW_SRC_PROP_WIDTH,
    RS_RAW_SRC_PROP_HEIGHT,
    RS_RAW_SRC_PROP_BAND_COUNT,
    RS_RAW_SRC_PROP_PIXEL_DEPTH,
    RS_RAW_SRC_PROP_FPS,
    RS_RAW_SRC_PROP_LAST
};

/* Utility functions */
void rs_raw_src_install_properties(GObjectClass *gobject_class);
void rs_raw_src_set_property(GObject      *object,
                             guint         prop_id,
                             const GValue *value,
                             GParamSpec   *pspec);
void rs_raw_src_get_property(GObject    *object,
                             guint       prop_id,
                             GValue     *value,
                             GParamSpec *pspec);

G_END_DECLS

#endif /* __RS_RAW_SRC_H__ */
