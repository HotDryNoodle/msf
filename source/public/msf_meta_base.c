/* MSF MetaData Base Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "msf_meta_base.h"
#include <string.h>
// #include <json-glib/json-glib.h>

GST_DEBUG_CATEGORY_STATIC(msf_meta_debug);
#define GST_CAT_DEFAULT msf_meta_debug

/* Private data structure for MsfMetaDataSrc */
typedef struct {
    /* Properties */
    gchar *location;                /* 数据源位置 */
    MsfMetaFormat data_format;      /* 数据格式 */
    
    /* Internal state */
    GstClockTime base_time;
    guint64 frame_number;
} MsfMetaDataSrcPrivate;

/* MsfBaseMeta implementation */
static gboolean msf_base_meta_init(GstMeta *meta, gpointer params, GstBuffer *buffer);
static gboolean msf_base_meta_transform(GstBuffer *transbuf, GstMeta *meta, 
                                       GstBuffer *buffer, GQuark type, gpointer data);
static void msf_base_meta_free(GstMeta *meta, GstBuffer *buffer);

GType msf_base_meta_api_get_type(void) {
    static GType type;
    static const gchar *tags[] = { "video", NULL };
    
    if (g_once_init_enter(&type)) {
        /* 若已存在同名类型，直接复用，避免重复注册引发 CRITICAL */
        GType existing = g_type_from_name("MsfBaseMetaAPI");
        GType _type = existing ? existing : gst_meta_api_type_register("MsfBaseMetaAPI", tags);
        g_once_init_leave(&type, _type);
    }
    return type;
}

const GstMetaInfo *msf_base_meta_get_info(void) {
    static const GstMetaInfo *meta_info = NULL;
    
    if (g_once_init_enter(&meta_info)) {
        const GstMetaInfo *mi = gst_meta_register(MSF_BASE_META_API_TYPE,
                                                 "MsfBaseMeta",
                                                 sizeof(MsfBaseMeta),
                                                 msf_base_meta_init,
                                                 msf_base_meta_free,
                                                 msf_base_meta_transform);
        g_once_init_leave(&meta_info, mi);
    }
    return meta_info;
}

static gboolean msf_base_meta_init(GstMeta *meta, gpointer params, GstBuffer *buffer) {
    MsfBaseMeta *msf_meta = (MsfBaseMeta *)meta;
    
    msf_meta->timestamp = GST_CLOCK_TIME_NONE;
    msf_meta->sequence_number = 0;
    
    return TRUE;
}

static void msf_base_meta_free(GstMeta *meta, GstBuffer *buffer) {
    /* Nothing to free for base meta */
}

static gboolean msf_base_meta_transform(GstBuffer *transbuf, GstMeta *meta,
                                       GstBuffer *buffer, GQuark type, gpointer data) {
    /* Copy metadata to transformed buffer */
    MsfBaseMeta *src_meta = (MsfBaseMeta *)meta;
    MsfBaseMeta *dst_meta = (MsfBaseMeta *)gst_buffer_add_meta(transbuf, 
                                                              MSF_BASE_META_INFO, 
                                                              NULL);
    if (dst_meta) {
        dst_meta->timestamp = src_meta->timestamp;
        dst_meta->sequence_number = src_meta->sequence_number;
    }
    
    return TRUE;
}

/* MetaDataSrc Abstract Base Class */
G_DEFINE_ABSTRACT_TYPE_WITH_PRIVATE(MsfMetaDataSrc, msf_metadata_src, GST_TYPE_PUSH_SRC);

static void msf_metadata_src_class_init(MsfMetaDataSrcClass *klass) {
    GstElementClass *element_class = GST_ELEMENT_CLASS(klass);
    
    gst_element_class_set_static_metadata(element_class,
                                         "MSF MetaData Source Base",
                                         "Source/MetaData",
                                         "Abstract base class for metadata sources",
                                         "MSF Project");
                                         
    GST_DEBUG_CATEGORY_INIT(msf_meta_debug, "msfmeta", 0, "MSF MetaData");
}

static void msf_metadata_src_init(MsfMetaDataSrc *src) {
    MsfMetaDataSrcPrivate *priv = msf_metadata_src_get_instance_private(src);
    
    priv->location = NULL;
    priv->data_format = MSF_META_FORMAT_UNKNOWN;
    priv->base_time = GST_CLOCK_TIME_NONE;
    priv->frame_number = 0;
}

/* RsImageMeta implementation */
static gboolean rs_image_meta_init(GstMeta *meta, gpointer params, GstBuffer *buffer);
static gboolean rs_image_meta_transform(GstBuffer *transbuf, GstMeta *meta,
                                       GstBuffer *buffer, GQuark type, gpointer data);
static void rs_image_meta_free(GstMeta *meta, GstBuffer *buffer);

GType rs_image_meta_api_get_type(void) {
    static GType type;
    static const gchar *tags[] = { "video", "rs-image", NULL };
    
    if (g_once_init_enter(&type)) {
        /* 若已存在同名类型，直接复用，避免重复注册引发 CRITICAL */
        GType existing = g_type_from_name("RsImageMetaAPI");
        GType _type = existing ? existing : gst_meta_api_type_register("RsImageMetaAPI", tags);
        g_once_init_leave(&type, _type);
    }
    return type;
}

const GstMetaInfo *rs_image_meta_get_info(void) {
    static const GstMetaInfo *meta_info = NULL;
    
    if (g_once_init_enter(&meta_info)) {
        const GstMetaInfo *mi = gst_meta_register(RS_IMAGE_META_API_TYPE,
                                                 "RsImageMeta",
                                                 sizeof(RsImageMeta),
                                                 rs_image_meta_init,
                                                 rs_image_meta_free,
                                                 rs_image_meta_transform);
        g_once_init_leave(&meta_info, mi);
    }
    return meta_info;
}

static gboolean rs_image_meta_init(GstMeta *meta, gpointer params, GstBuffer *buffer) {
    RsImageMeta *rs_meta = (RsImageMeta *)meta;
    
    /* Initialize base meta */
    msf_base_meta_init(meta, params, buffer);
    
    /* Initialize geo_info */
    memset(rs_meta->geo_info.geo_transform, 0, sizeof(rs_meta->geo_info.geo_transform));
    rs_meta->geo_info.projection = NULL;
    rs_meta->geo_info.coordinate_system = NULL;
    
    /* Initialize image_info */
    rs_meta->image_info.width = 0;
    rs_meta->image_info.height = 0;
    rs_meta->image_info.band_count = 0;
    rs_meta->image_info.pixel_depth = 0;
    rs_meta->image_info.format = GST_VIDEO_FORMAT_UNKNOWN;
    
    /* Initialize sensor_info */
    rs_meta->sensor_info.sensor_name = NULL;
    rs_meta->sensor_info.satellite_name = NULL;
    rs_meta->sensor_info.acquisition_time = GST_CLOCK_TIME_NONE;
    
    return TRUE;
}

static void rs_image_meta_free(GstMeta *meta, GstBuffer *buffer) {
    RsImageMeta *rs_meta = (RsImageMeta *)meta;
    
    g_free(rs_meta->geo_info.projection);
    g_free(rs_meta->geo_info.coordinate_system);
    g_free(rs_meta->sensor_info.sensor_name);
    g_free(rs_meta->sensor_info.satellite_name);
}

static gboolean rs_image_meta_transform(GstBuffer *transbuf, GstMeta *meta,
                                       GstBuffer *buffer, GQuark type, gpointer data) {
    RsImageMeta *src_meta = (RsImageMeta *)meta;
    RsImageMeta *dst_meta = gst_buffer_add_rs_image_meta(transbuf,
                                                        src_meta->image_info.width,
                                                        src_meta->image_info.height,
                                                        src_meta->image_info.band_count);
    if (dst_meta) {
        /* Copy all metadata */
        dst_meta->base_meta.timestamp = src_meta->base_meta.timestamp;
        dst_meta->base_meta.sequence_number = src_meta->base_meta.sequence_number;
        
        memcpy(dst_meta->geo_info.geo_transform, src_meta->geo_info.geo_transform, 
               sizeof(dst_meta->geo_info.geo_transform));
        dst_meta->geo_info.projection = g_strdup(src_meta->geo_info.projection);
        dst_meta->geo_info.coordinate_system = g_strdup(src_meta->geo_info.coordinate_system);
        
        dst_meta->image_info = src_meta->image_info;
        
        dst_meta->sensor_info.sensor_name = g_strdup(src_meta->sensor_info.sensor_name);
        dst_meta->sensor_info.satellite_name = g_strdup(src_meta->sensor_info.satellite_name);
        dst_meta->sensor_info.acquisition_time = src_meta->sensor_info.acquisition_time;
    }
    
    return TRUE;
}

/* Helper functions */
RsImageMeta *gst_buffer_add_rs_image_meta(GstBuffer *buffer, 
                                          guint width, 
                                          guint height, 
                                          guint band_count) {
    RsImageMeta *meta;
    
    g_return_val_if_fail(GST_IS_BUFFER(buffer), NULL);
    
    meta = (RsImageMeta *)gst_buffer_add_meta(buffer, RS_IMAGE_META_INFO, NULL);
    
    if (meta) {
        meta->image_info.width = width;
        meta->image_info.height = height;
        meta->image_info.band_count = band_count;
    }
    
    return meta;
}

RsImageMeta *gst_buffer_get_rs_image_meta(GstBuffer *buffer) {
    g_return_val_if_fail(GST_IS_BUFFER(buffer), NULL);
    
    return (RsImageMeta *)gst_buffer_get_meta(buffer, RS_IMAGE_META_API_TYPE);
}

void rs_image_meta_set_geo_transform(RsImageMeta *meta, gdouble *transform) {
    g_return_if_fail(meta != NULL);
    g_return_if_fail(transform != NULL);
    
    memcpy(meta->geo_info.geo_transform, transform, 6 * sizeof(gdouble));
}

void rs_image_meta_set_projection(RsImageMeta *meta, const gchar *projection) {
    g_return_if_fail(meta != NULL);
    
    g_free(meta->geo_info.projection);
    meta->geo_info.projection = g_strdup(projection);
}

void rs_image_meta_set_sensor_info(RsImageMeta *meta, 
                                   const gchar *sensor_name, 
                                   const gchar *satellite_name) {
    g_return_if_fail(meta != NULL);
    
    g_free(meta->sensor_info.sensor_name);
    g_free(meta->sensor_info.satellite_name);
    
    meta->sensor_info.sensor_name = g_strdup(sensor_name);
    meta->sensor_info.satellite_name = g_strdup(satellite_name);
}
