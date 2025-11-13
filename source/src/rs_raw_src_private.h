/* MSF Remote Sensing Raw Source Private Header
 * Copyright (C) 2025 MSF Project
 */

#ifndef __RS_RAW_SRC_PRIVATE_H__
#define __RS_RAW_SRC_PRIVATE_H__

#include "rs_raw_src.h"

G_BEGIN_DECLS

/* Forward declaration */
typedef struct _RsRawSrcPrivate RsRawSrcPrivate;

/* Property accessors */
const gchar *rs_raw_src_get_location(RsRawSrc *src);
void rs_raw_src_set_location(RsRawSrc *src, const gchar *location);

guint rs_raw_src_get_width(RsRawSrc *src);
void rs_raw_src_set_width(RsRawSrc *src, guint width);

guint rs_raw_src_get_height(RsRawSrc *src);
void rs_raw_src_set_height(RsRawSrc *src, guint height);

guint rs_raw_src_get_band_count(RsRawSrc *src);
void rs_raw_src_set_band_count(RsRawSrc *src, guint band_count);

guint rs_raw_src_get_pixel_depth(RsRawSrc *src);
void rs_raw_src_set_pixel_depth(RsRawSrc *src, guint pixel_depth);

GstVideoFormat rs_raw_src_get_format(RsRawSrc *src);
void rs_raw_src_set_format(RsRawSrc *src, GstVideoFormat format);

guint rs_raw_src_get_fps_n(RsRawSrc *src);
guint rs_raw_src_get_fps_d(RsRawSrc *src);
void rs_raw_src_set_fps(RsRawSrc *src, guint fps_n, guint fps_d);

guint64 rs_raw_src_get_frame_number(RsRawSrc *src);
void rs_raw_src_increment_frame_number(RsRawSrc *src);

G_END_DECLS

#endif /* __RS_RAW_SRC_PRIVATE_H__ */
