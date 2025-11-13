/* MSF Remote Sensing Raw Source Base Class Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "rs_raw_src.h"
#include <gst/video/video.h>
#include <stdio.h>

GST_DEBUG_CATEGORY_STATIC(rs_raw_src_debug);
#define GST_CAT_DEFAULT rs_raw_src_debug

/* Private data structure for RsRawSrc */
typedef struct {
    /* Common properties for all RS sources */
    gchar *location;        /* 数据源位置 */
    GstCaps *caps;         /* 源caps */
    
    /* Image parameters */
    guint width;           /* 图像宽度 */
    guint height;          /* 图像高度 */
    guint band_count;      /* 波段数 */
    guint pixel_depth;     /* 像素深度 */
    GstVideoFormat format; /* 像素格式 */
    
    /* Timing */
    guint fps_n;           /* 帧率分子 */
    guint fps_d;           /* 帧率分母 */
    
    /* State */
    gboolean header_parsed;
    guint64 frame_number;
    GstClockTime base_time;
} RsRawSrcPrivate;

#define DEFAULT_LOCATION NULL
#define DEFAULT_WIDTH 1024
#define DEFAULT_HEIGHT 1024
#define DEFAULT_BAND_COUNT 1
#define DEFAULT_PIXEL_DEPTH 8
#define DEFAULT_FPS_N 30
#define DEFAULT_FPS_D 1

enum {
    PROP_0,
    PROP_LOCATION,
    PROP_WIDTH,
    PROP_HEIGHT,
    PROP_BAND_COUNT,
    PROP_PIXEL_DEPTH,
    PROP_FPS,
    LAST_PROP
};

static GParamSpec *properties[LAST_PROP];

/* GstBaseSrc methods */
static gboolean rs_raw_src_start(GstBaseSrc *basesrc);
static gboolean rs_raw_src_stop(GstBaseSrc *basesrc);
static GstCaps *rs_raw_src_get_caps(GstBaseSrc *basesrc, GstCaps *filter);
static gboolean rs_raw_src_set_caps(GstBaseSrc *basesrc, GstCaps *caps);

G_DEFINE_ABSTRACT_TYPE_WITH_CODE(RsRawSrc, rs_raw_src, GST_TYPE_PUSH_SRC,
    G_ADD_PRIVATE(RsRawSrc)
    GST_DEBUG_CATEGORY_INIT(rs_raw_src_debug, "rsrawsrc", 0, 
                           "Remote Sensing Raw Source Base"));

static void rs_raw_src_class_init(RsRawSrcClass *klass) {
    GObjectClass *gobject_class = G_OBJECT_CLASS(klass);
    GstElementClass *element_class = GST_ELEMENT_CLASS(klass);
    GstBaseSrcClass *basesrc_class = GST_BASE_SRC_CLASS(klass);
    
    gobject_class->set_property = rs_raw_src_set_property;
    gobject_class->get_property = rs_raw_src_get_property;
    
    /* Install common properties */
    properties[PROP_LOCATION] =
        g_param_spec_string("location", "Location", 
                           "Location of the data file to read",
                           DEFAULT_LOCATION,
                           G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
                           
    properties[PROP_WIDTH] =
        g_param_spec_uint("width", "Width", 
                         "Image width",
                         1, G_MAXUINT, DEFAULT_WIDTH,
                         G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
                         
    properties[PROP_HEIGHT] =
        g_param_spec_uint("height", "Height", 
                         "Image height", 
                         1, G_MAXUINT, DEFAULT_HEIGHT,
                         G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
                         
    properties[PROP_BAND_COUNT] =
        g_param_spec_uint("band-count", "Band Count", 
                         "Number of spectral bands",
                         1, G_MAXUINT, DEFAULT_BAND_COUNT,
                         G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
                         
    properties[PROP_PIXEL_DEPTH] =
        g_param_spec_uint("pixel-depth", "Pixel Depth", 
                         "Bits per pixel",
                         1, 32, DEFAULT_PIXEL_DEPTH,
                         G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
                         
    properties[PROP_FPS] =
        g_param_spec_string("fps", "Frame Rate", 
                           "Frame rate (fps_n/fps_d format, e.g., '30/1')",
                           "30/1",
                           G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
    
    g_object_class_install_properties(gobject_class, LAST_PROP, properties);
    
    /* Set element metadata */
    gst_element_class_set_static_metadata(element_class,
                                         "Remote Sensing Raw Source",
                                         "Source/Video",
                                         "Abstract base for remote sensing data sources",
                                         "MSF Project");
    
    /* Set virtual method implementations */
    basesrc_class->start = GST_DEBUG_FUNCPTR(rs_raw_src_start);
    basesrc_class->stop = GST_DEBUG_FUNCPTR(rs_raw_src_stop);
    basesrc_class->get_caps = GST_DEBUG_FUNCPTR(rs_raw_src_get_caps);
    basesrc_class->set_caps = GST_DEBUG_FUNCPTR(rs_raw_src_set_caps);
}

static void rs_raw_src_init(RsRawSrc *src) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    
    priv->location = g_strdup(DEFAULT_LOCATION);
    priv->caps = NULL;
    
    /* Initialize image parameters */
    priv->width = DEFAULT_WIDTH;
    priv->height = DEFAULT_HEIGHT;
    priv->band_count = DEFAULT_BAND_COUNT;
    priv->pixel_depth = DEFAULT_PIXEL_DEPTH;
    priv->format = GST_VIDEO_FORMAT_GRAY8; /* Default format */
    
    /* Initialize timing */
    priv->fps_n = DEFAULT_FPS_N;
    priv->fps_d = DEFAULT_FPS_D;
    
    /* Initialize state */
    priv->header_parsed = FALSE;
    priv->frame_number = 0;
    priv->base_time = GST_CLOCK_TIME_NONE;
}

void rs_raw_src_set_property(GObject *object, guint prop_id,
                            const GValue *value, GParamSpec *pspec) {
    RsRawSrc *src = RS_RAW_SRC(object);
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    
    switch (prop_id) {
        case PROP_LOCATION:
            g_free(priv->location);
            priv->location = g_value_dup_string(value);
            break;
        case PROP_WIDTH:
            priv->width = g_value_get_uint(value);
            break;
        case PROP_HEIGHT:
            priv->height = g_value_get_uint(value);
            break;
        case PROP_BAND_COUNT:
            priv->band_count = g_value_get_uint(value);
            break;
        case PROP_PIXEL_DEPTH:
            priv->pixel_depth = g_value_get_uint(value);
            /* Update format based on pixel depth */
            if (priv->pixel_depth <= 8) {
                priv->format = GST_VIDEO_FORMAT_GRAY8;
            } else if (priv->pixel_depth <= 16) {
                priv->format = GST_VIDEO_FORMAT_GRAY16_LE;
            }
            break;
        case PROP_FPS: {
            const gchar *fps_str = g_value_get_string(value);
            if (fps_str && sscanf(fps_str, "%u/%u", &priv->fps_n, &priv->fps_d) == 2) {
                if (priv->fps_d == 0) priv->fps_d = 1;
            }
            break;
        }
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

void rs_raw_src_get_property(GObject *object, guint prop_id,
                            GValue *value, GParamSpec *pspec) {
    RsRawSrc *src = RS_RAW_SRC(object);
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    
    switch (prop_id) {
        case PROP_LOCATION:
            g_value_set_string(value, priv->location);
            break;
        case PROP_WIDTH:
            g_value_set_uint(value, priv->width);
            break;
        case PROP_HEIGHT:
            g_value_set_uint(value, priv->height);
            break;
        case PROP_BAND_COUNT:
            g_value_set_uint(value, priv->band_count);
            break;
        case PROP_PIXEL_DEPTH:
            g_value_set_uint(value, priv->pixel_depth);
            break;
        case PROP_FPS: {
            gchar *fps_str = g_strdup_printf("%u/%u", priv->fps_n, priv->fps_d);
            g_value_set_string(value, fps_str);
            g_free(fps_str);
            break;
        }
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static gboolean rs_raw_src_start(GstBaseSrc *basesrc) {
    RsRawSrc *src = RS_RAW_SRC(basesrc);
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    RsRawSrcClass *klass = RS_RAW_SRC_GET_CLASS(src);
    
    if (!priv->location) {
        GST_ERROR_OBJECT(src, "No location specified");
        return FALSE;
    }
    
    /* Parse header if method is implemented */
    if (klass->parse_header) {
        if (!klass->parse_header(src)) {
            GST_ERROR_OBJECT(src, "Failed to parse header");
            return FALSE;
        }
        priv->header_parsed = TRUE;
    }
    
    priv->base_time = gst_util_get_timestamp();
    priv->frame_number = 0;
    
    GST_INFO_OBJECT(src, "Started RS raw source: %dx%dx%d, %d bands",
                    priv->width, priv->height, priv->pixel_depth, priv->band_count);
    
    return TRUE;
}

static gboolean rs_raw_src_stop(GstBaseSrc *basesrc) {
    RsRawSrc *src = RS_RAW_SRC(basesrc);
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    
    priv->header_parsed = FALSE;
    priv->frame_number = 0;
    priv->base_time = GST_CLOCK_TIME_NONE;
    
    GST_INFO_OBJECT(src, "Stopped RS raw source");
    
    return TRUE;
}

static GstCaps *rs_raw_src_get_caps(GstBaseSrc *basesrc, GstCaps *filter) {
    RsRawSrc *src = RS_RAW_SRC(basesrc);
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    RsRawSrcClass *klass = RS_RAW_SRC_GET_CLASS(src);
    GstCaps *caps = NULL;
    
    /* Try subclass implementation first */
    if (klass->get_caps) {
        caps = klass->get_caps(src);
    }
GST_WARNING("Caps ptr::%p", (void*)caps);
    /* Fallback to default video caps */
    if (!caps) {
        GstVideoInfo info;
        gst_video_info_init(&info);
        gst_video_info_set_format(&info, priv->format, priv->width, priv->height);
        info.fps_n = priv->fps_n;
        info.fps_d = priv->fps_d;
GST_WARNING("capscapscapscapscapscapscapscapscaps");
        caps = gst_video_info_to_caps(&info);
    }
    
    if (filter) {
        GstCaps *intersection = gst_caps_intersect_full(filter, caps, 
                                                       GST_CAPS_INTERSECT_FIRST);
        gst_caps_unref(caps);
        caps = intersection;
GST_WARNING("filterfilterfilterfilterfilterfilterfilter");
    }
    
    GST_DEBUG_OBJECT(src, "Returning caps: %" GST_PTR_FORMAT, caps);
    
    return caps;
}

static gboolean rs_raw_src_set_caps(GstBaseSrc *basesrc, GstCaps *caps) {
    RsRawSrc *src = RS_RAW_SRC(basesrc);
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    GstVideoInfo info;
    
    if (!gst_video_info_from_caps(&info, caps)) {
        GST_ERROR_OBJECT(src, "Failed to parse caps");
        return FALSE;
    }
    
    /* Update internal parameters from caps */
    priv->width = GST_VIDEO_INFO_WIDTH(&info);
    priv->height = GST_VIDEO_INFO_HEIGHT(&info);
    priv->format = GST_VIDEO_INFO_FORMAT(&info);
    priv->fps_n = GST_VIDEO_INFO_FPS_N(&info);
    priv->fps_d = GST_VIDEO_INFO_FPS_D(&info);
    
    if (priv->caps) {
        gst_caps_unref(priv->caps);
    }
    priv->caps = gst_caps_ref(caps);
    
    GST_INFO_OBJECT(src, "Caps set to: %" GST_PTR_FORMAT, caps);
    
    return TRUE;
}

/* Property accessor functions for subclasses */
const gchar *rs_raw_src_get_location(RsRawSrc *src) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    return priv->location;
}

void rs_raw_src_set_location(RsRawSrc *src, const gchar *location) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    g_free(priv->location);
    priv->location = g_strdup(location);
}

guint rs_raw_src_get_width(RsRawSrc *src) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    return priv->width;
}

void rs_raw_src_set_width(RsRawSrc *src, guint width) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    priv->width = width;
}

guint rs_raw_src_get_height(RsRawSrc *src) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    return priv->height;
}

void rs_raw_src_set_height(RsRawSrc *src, guint height) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    priv->height = height;
}

guint rs_raw_src_get_band_count(RsRawSrc *src) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    return priv->band_count;
}

void rs_raw_src_set_band_count(RsRawSrc *src, guint band_count) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    priv->band_count = band_count;
}

guint rs_raw_src_get_pixel_depth(RsRawSrc *src) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    return priv->pixel_depth;
}

void rs_raw_src_set_pixel_depth(RsRawSrc *src, guint pixel_depth) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    priv->pixel_depth = pixel_depth;
}

GstVideoFormat rs_raw_src_get_format(RsRawSrc *src) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    return priv->format;
}

void rs_raw_src_set_format(RsRawSrc *src, GstVideoFormat format) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    priv->format = format;
}

guint rs_raw_src_get_fps_n(RsRawSrc *src) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    return priv->fps_n;
}

guint rs_raw_src_get_fps_d(RsRawSrc *src) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    return priv->fps_d;
}

void rs_raw_src_set_fps(RsRawSrc *src, guint fps_n, guint fps_d) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    priv->fps_n = fps_n;
    priv->fps_d = fps_d;
}

guint64 rs_raw_src_get_frame_number(RsRawSrc *src) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    return priv->frame_number;
}

void rs_raw_src_increment_frame_number(RsRawSrc *src) {
    RsRawSrcPrivate *priv = rs_raw_src_get_instance_private(src);
    priv->frame_number++;
}

/* Utility functions for subclasses */
void rs_raw_src_install_properties(GObjectClass *gobject_class) {
    /* This can be used by subclasses if they want to extend properties */
    if (properties[PROP_LOCATION]) {
        g_object_class_install_properties(gobject_class, LAST_PROP, properties);
    }
}
