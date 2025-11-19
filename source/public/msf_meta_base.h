/* MSF MetaData Base Header
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef __MSF_META_BASE_H__
#define __MSF_META_BASE_H__

#include <gst/gst.h>
#include <gst/base/gstpushsrc.h>
#include <gst/video/video.h>

G_BEGIN_DECLS

// /* MSF Generic Meta Structure - 统一的 meta 容器 */
// typedef struct _MsfGenericMeta MsfGenericMeta;

// struct _MsfGenericMeta {
//     GstMeta meta;           /* GStreamer 标准 meta 头（必须是第一个字段） */
//     gpointer data;          /* 序列化后的数据指针 */
//     gsize data_size;        /* 数据大小 */
// };

/* MSF Base Meta Structure */
typedef struct _MsfBaseMeta MsfBaseMeta;
typedef struct _MsfBaseMetaClass MsfBaseMetaClass;

struct _MsfBaseMeta {
    GstMeta meta;
    
    /* Common metadata fields */
    GstClockTime timestamp;     /* 时间戳 */
    guint64 sequence_number;    /* 序列号 */
    
    /* Virtual functions */
    gchar* (*serialize)(MsfBaseMeta *meta);
    gboolean (*deserialize)(MsfBaseMeta *meta, const gchar *data);
};

/* Meta API functions */
GType msf_base_meta_api_get_type(void);
#define MSF_BASE_META_API_TYPE (msf_base_meta_api_get_type())

const GstMetaInfo *msf_base_meta_get_info(void);
#define MSF_BASE_META_INFO (msf_base_meta_get_info())

/* MetaDataSrc Abstract Base Class */
#define GST_TYPE_MSF_METADATA_SRC (msf_metadata_src_get_type())
G_DECLARE_DERIVABLE_TYPE(MsfMetaDataSrc, msf_metadata_src, MSF, METADATA_SRC, GstPushSrc)

typedef enum {
    MSF_META_FORMAT_UNKNOWN,
    MSF_META_FORMAT_BINARY,
    MSF_META_FORMAT_JSON,
    MSF_META_FORMAT_XML,
    MSF_META_FORMAT_CUSTOM
} MsfMetaFormat;

struct _MsfMetaDataSrcClass {
    GstPushSrcClass parent_class;
    
    /* Virtual methods */
    gboolean (*parse_metadata)(MsfMetaDataSrc *src, GstBuffer *buffer);
    MsfBaseMeta* (*create_meta)(MsfMetaDataSrc *src);
};

/* RsImageMeta - Remote Sensing Image Metadata */
typedef struct _RsImageMeta RsImageMeta;

struct _RsImageMeta {
    MsfBaseMeta base_meta;
    
    /* Geometric information */
    struct {
        gdouble geo_transform[6];   /* 地理变换参数 */
        gchar *projection;          /* 投影字符串(WKT格式) */
        gchar *coordinate_system;   /* 坐标系统 */
    } geo_info;
    
    /* Image properties */
    struct {
        guint width;                /* 图像宽度 */
        guint height;               /* 图像高度 */
        guint band_count;           /* 波段数 */
        guint pixel_depth;          /* 像素深度(bits) */
        GstVideoFormat format;      /* 像素格式 */
    } image_info;
    
    /* Sensor information */
    struct {
        gchar *sensor_name;         /* 传感器名称 */
        gchar *satellite_name;      /* 卫星名称 */
        GstClockTime acquisition_time; /* 获取时间 */
    } sensor_info;
};

/* RsImageMeta API functions */
GType rs_image_meta_api_get_type(void);
#define RS_IMAGE_META_API_TYPE (rs_image_meta_api_get_type())

const GstMetaInfo *rs_image_meta_get_info(void);
#define RS_IMAGE_META_INFO (rs_image_meta_get_info())

/* Helper functions */
RsImageMeta *gst_buffer_add_rs_image_meta(GstBuffer *buffer, 
                                          guint width, 
                                          guint height, 
                                          guint band_count);

RsImageMeta *gst_buffer_get_rs_image_meta(GstBuffer *buffer);

void rs_image_meta_set_geo_transform(RsImageMeta *meta, gdouble *transform);
void rs_image_meta_set_projection(RsImageMeta *meta, const gchar *projection);
void rs_image_meta_set_sensor_info(RsImageMeta *meta, 
                                   const gchar *sensor_name, 
                                   const gchar *satellite_name);

G_END_DECLS

#endif /* __MSF_META_BASE_H__ */
