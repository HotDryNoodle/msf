/* MSF Binary File Source Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "bin_file_src.h"
#include "rs_raw_src_private.h"
#include "msf_meta_base.h"
#include <errno.h>
#include <string.h>

GST_DEBUG_CATEGORY_STATIC(bin_file_src_debug);
#define GST_CAT_DEFAULT bin_file_src_debug

/* Default values based on design specification */
#define DEFAULT_CURRENT_OFFSET 0
#define DEFAULT_STRIDE_OFFSET 16
#define DEFAULT_HAS_HEADER FALSE
#define DEFAULT_HEADER_SIZE 0
#define DEFAULT_EACH_BLOCK_SIZE (6448 * 4096)
#define DEFAULT_FILE_FORMAT RS_RAW_FORMAT_CDG0_0

#define CDG_RSIMAGE_WIDTH   (4096)    
#define CDG_RSIMAGE_HEIGHT  (4096)
#define CDG_RSIMAGE_BAND_COUNT (0)
#define CDG_PIXEL_DEPTH        (10)


enum {
    PROP_0 = RS_RAW_SRC_PROP_LAST,
    PROP_CURRENT_OFFSET,
    PROP_STRIDE_OFFSET,
    PROP_FILE_FORMAT,
    LAST_PROP
};

/* Simplified property handling - no global array */

/* Pad template - Fixed caps format */
static GstStaticPadTemplate src_template = GST_STATIC_PAD_TEMPLATE(
    "src",
    GST_PAD_SRC,
    GST_PAD_ALWAYS,
    GST_STATIC_CAPS(
        "video/x-raw, "
        "format=(string)GRAY8, "
        "width=(int)[1,2147483647], "
        "height=(int)[1,2147483647], "
        "framerate=(fraction)[0/1,2147483647/1]; "

    )
);

/* Function prototypes */
static void bin_file_src_finalize(GObject *object);
static void bin_file_src_set_property(GObject *object, guint prop_id,
                                      const GValue *value, GParamSpec *pspec);
static void bin_file_src_get_property(GObject *object, guint prop_id,
                                      GValue *value, GParamSpec *pspec);

/* RsRawSrc virtual methods */
static gboolean bin_file_src_parse_header(RsRawSrc *src);
static gboolean bin_file_src_read_metadata(RsRawSrc *src, RsImageMeta *meta);
static GstCaps *bin_file_src_get_caps(RsRawSrc *src);

/* GstBaseSrc/GstPushSrc methods */
static gboolean bin_file_src_start(GstBaseSrc *basesrc);
static gboolean bin_file_src_stop(GstBaseSrc *basesrc);
static GstFlowReturn bin_file_src_create(GstPushSrc *pushsrc, GstBuffer **buf);

G_DEFINE_TYPE_WITH_CODE(BinFileSrc, bin_file_src, GST_TYPE_RS_RAW_SRC,
    GST_DEBUG_CATEGORY_INIT(bin_file_src_debug, "binfilesrc", 0, 
                           "Binary File Source for Remote Sensing Data"));

static void bin_file_src_class_init(BinFileSrcClass *klass) {
    GObjectClass *gobject_class = G_OBJECT_CLASS(klass);
    GstElementClass *element_class = GST_ELEMENT_CLASS(klass);
    GstBaseSrcClass *basesrc_class = GST_BASE_SRC_CLASS(klass);
    GstPushSrcClass *pushsrc_class = GST_PUSH_SRC_CLASS(klass);
    RsRawSrcClass *rsrawsrc_class = RS_RAW_SRC_CLASS(klass);
    
    gobject_class->finalize = bin_file_src_finalize;
    gobject_class->set_property = bin_file_src_set_property;
    gobject_class->get_property = bin_file_src_get_property;
    
    /* Install only public properties - others remain private */
    g_object_class_install_property(gobject_class, PROP_CURRENT_OFFSET,
        g_param_spec_int64("current-offset", "Current Offset",
                          "Current read offset in file",
                          0, G_MAXINT64, DEFAULT_CURRENT_OFFSET,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));
                        
    g_object_class_install_property(gobject_class, PROP_STRIDE_OFFSET,
        g_param_spec_int64("stride-offset", "Stride Offset",
                          "Stride offset for reading next data block",
                          1, G_MAXINT64, DEFAULT_STRIDE_OFFSET,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));
                           
    g_object_class_install_property(gobject_class, PROP_FILE_FORMAT,
        g_param_spec_int("file-format", "File Format",
                        "Remote sensing data file format type",
                        RS_RAW_FORMAT_UNKNOWN, RS_RAW_FORMAT_CDG1_0, DEFAULT_FILE_FORMAT,
                        G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));
    
    /* Set element metadata */
    gst_element_class_set_static_metadata(element_class,
                                         "Binary File Source",
                                         "Source/Video/File",
                                         "Read remote sensing data from binary files",
                                         "MSF Project");
                                         
    /* Add pad template */
    gst_element_class_add_static_pad_template(element_class, &src_template);
    
    /* Set virtual method implementations */
    basesrc_class->start = GST_DEBUG_FUNCPTR(bin_file_src_start);
    basesrc_class->stop = GST_DEBUG_FUNCPTR(bin_file_src_stop);
    pushsrc_class->create = GST_DEBUG_FUNCPTR(bin_file_src_create);
    
    rsrawsrc_class->parse_header = bin_file_src_parse_header;
    rsrawsrc_class->get_caps = bin_file_src_get_caps;
}

static void bin_file_src_init(BinFileSrc *src) {
    // 初始化 parent
    RsRawSrc* rsrawsrc = RS_RAW_SRC(src);
    rs_raw_src_set_width(rsrawsrc, CDG_RSIMAGE_WIDTH);
    rs_raw_src_set_height(rsrawsrc, CDG_RSIMAGE_HEIGHT);
    rs_raw_src_set_band_count(rsrawsrc, CDG_RSIMAGE_BAND_COUNT);
    rs_raw_src_set_pixel_depth(rsrawsrc, CDG_PIXEL_DEPTH);
    // GstVideoFormat format = GST_VIDEO_FORMAT_GRAY8;
    rs_raw_src_set_format(rsrawsrc, GST_VIDEO_FORMAT_GRAY8);
    
    /* Initialize file handling - 文件操作 */
    src->file = NULL;
    src->file_size = 0;
    src->current_offset = DEFAULT_CURRENT_OFFSET;
    src->stride_offset = DEFAULT_STRIDE_OFFSET;
    src->is_eos = FALSE;
    src->has_header = DEFAULT_HAS_HEADER;
    src->header_size = DEFAULT_HEADER_SIZE;
    
    /* 读入数据缓存 */
    src->read_buf = NULL;
    src->each_block_size = DEFAULT_EACH_BLOCK_SIZE;
    
    /* 格式工厂进行格式转换 */
    src->factory_handle = NULL;
    src->file_format = DEFAULT_FILE_FORMAT;
    /* 缓存好的 caps */
    src->cached_caps = NULL;
}

static void bin_file_src_finalize(GObject *object) {
    BinFileSrc *src = MSF_BIN_FILE_SRC(object);
    
    if (src->file) {
        fclose(src->file);
        src->file = NULL;
    }
    
    if(src->read_buf) {
        gst_buffer_unref(src->read_buf);
        src->read_buf = NULL;   /* 好习惯，避免野指针 */
    }
    
    /* Clean up format factory */
    if (src->factory_handle) {
        format_factory_destroy(src->factory_handle);
        src->factory_handle = NULL;
    }

    gst_clear_caps(&src->cached_caps);

    G_OBJECT_CLASS(bin_file_src_parent_class)->finalize(object);
}

static void bin_file_src_set_property(GObject *object, guint prop_id,
                                     const GValue *value, GParamSpec *pspec) {
    BinFileSrc *src = MSF_BIN_FILE_SRC(object);
    
    switch (prop_id) {
        case PROP_CURRENT_OFFSET:
            src->current_offset = g_value_get_int64(value);
            break;
        case PROP_STRIDE_OFFSET:
            src->stride_offset = g_value_get_int64(value);
            break;
        case PROP_FILE_FORMAT:
            src->file_format = (RsRawFormat)g_value_get_int(value);
            /* Recreate format factory if format changed */
            if (src->factory_handle) {
                format_factory_destroy(src->factory_handle);
                src->factory_handle = NULL;
            }
            break;
        default:
            /* Chain up to parent for base properties */
            G_OBJECT_CLASS(bin_file_src_parent_class)->set_property(object, prop_id, value, pspec);
            break;
    }
}

static void bin_file_src_get_property(GObject *object, guint prop_id,
                                     GValue *value, GParamSpec *pspec) {
    BinFileSrc *src = MSF_BIN_FILE_SRC(object);
    
    switch (prop_id) {
        case PROP_CURRENT_OFFSET:
            g_value_set_int64(value, src->current_offset);
            break;
        case PROP_STRIDE_OFFSET:
            g_value_set_int64(value, src->stride_offset);
            break;
        case PROP_FILE_FORMAT:
            g_value_set_int(value, src->file_format);
            break;
        default:
            /* Chain up to parent for base properties */
            G_OBJECT_CLASS(bin_file_src_parent_class)->get_property(object, prop_id, value, pspec);
            break;
    }
}

static gboolean bin_file_src_parse_header(RsRawSrc *rsrawsrc) {
    BinFileSrc *src = MSF_BIN_FILE_SRC(rsrawsrc);
    
    if (src->has_header && src->header_size > 0) {
        /* Skip header by seeking past it */
        if (fseek(src->file, src->header_size, SEEK_SET) != 0) {
            GST_ERROR_OBJECT(src, "Failed to skip header: %s", g_strerror(errno));
            return FALSE;
        }
        
        /* Adjust file size */
        src->file_size -= src->header_size;
    }
    
    GST_INFO_OBJECT(src, "Parsed header: header size = %zu", src->header_size);
    
    return TRUE;
}

static gboolean bin_file_src_read_metadata(RsRawSrc *rsrawsrc, RsImageMeta *meta) {
    BinFileSrc *src = MSF_BIN_FILE_SRC(rsrawsrc);
    
    /* Set basic image information */
    meta->image_info.width = rs_raw_src_get_width(rsrawsrc);
    meta->image_info.height = rs_raw_src_get_height(rsrawsrc);
    meta->image_info.band_count = rs_raw_src_get_band_count(rsrawsrc);
    meta->image_info.pixel_depth = rs_raw_src_get_pixel_depth(rsrawsrc);
    meta->image_info.format = rs_raw_src_get_format(rsrawsrc);
    
    /* Set sensor information */
    rs_image_meta_set_sensor_info(meta, "Unknown", "MSF Binary File");
    
    /* Set default geo-transform (identity) */
    gdouble geo_transform[6] = {0.0, 1.0, 0.0, 0.0, 0.0, -1.0};
    rs_image_meta_set_geo_transform(meta, geo_transform);
    
    GST_DEBUG_OBJECT(src, "Read metadata at offset %lld", 
                    (long long)src->current_offset);
    
    return TRUE;
}

static GstCaps *bin_file_src_get_caps(RsRawSrc *rsrawsrc) {
    BinFileSrc *src = MSF_BIN_FILE_SRC(rsrawsrc);

    if( G_UNLIKELY(NULL == src->cached_caps) ){
        GstVideoInfo info;
        gst_video_info_init(&info);
        gst_video_info_set_format(&info, rs_raw_src_get_format(rsrawsrc), 
                                rs_raw_src_get_width(rsrawsrc), rs_raw_src_get_height(rsrawsrc));

        /* 先忽略帧率，生成基础 caps */
        src->cached_caps = gst_video_info_to_caps(&info);
        /* 允许下游协商任意帧率 */
        GstStructure *s = gst_caps_get_structure(src->cached_caps, 0);
        gst_structure_remove_field(s, "framerate");
        // gst_structure_set(s, "framerate", GST_TYPE_FRACTION_RANGE,
        //                   60, 1, G_MAXINT, 1,
        //                   NULL);
        
    }
    GST_INFO_OBJECT(src, "Generated caps: %" GST_PTR_FORMAT, src->cached_caps);
    return gst_caps_ref(src->cached_caps);
}

static gboolean bin_file_src_start(GstBaseSrc *basesrc) {
    BinFileSrc *src = MSF_BIN_FILE_SRC(basesrc);
    RsRawSrc *rsrawsrc = RS_RAW_SRC(src);
    const gchar *location = rs_raw_src_get_location(rsrawsrc);
    if (!location) {
        GST_ERROR_OBJECT(src, "No location specified");
        return FALSE;
    }
    
    /* Open file */
    src->file = fopen(location, "rb");
    if (!src->file) {
        GST_ERROR_OBJECT(src, "Could not open file '%s': %s", 
                        location, g_strerror(errno));
        return FALSE;
    }

    /* Get file size */
    fseek(src->file, 0, SEEK_END);
    src->file_size = ftell(src->file);
    fseek(src->file, 0, SEEK_SET);
    
    GST_INFO_OBJECT(src, "Opened file '%s', size: %zu bytes", 
                   location, src->file_size);
    
    /* Reset reading state */
    src->current_offset = 0;
    src->is_eos = FALSE;
    
    /* Initialize format factory */
    if (!src->factory_handle) {
        src->factory_handle = format_factory_create(src->file_format);
        if (!src->factory_handle) {
            GST_ERROR_OBJECT(src, "Failed to create format factory for format %d", src->file_format);
            fclose(src->file);
            src->file = NULL;
            return FALSE;
        }
        
        /* Set format-specific properties */
        set_binfilesrc_property(src->factory_handle, src);
        
        GST_INFO_OBJECT(src, "Created format factory for format %d", src->file_format);
    }

    /* Allocate reading buffer based on block size */
    src->read_buf = gst_buffer_new_allocate(NULL, src->each_block_size, NULL);
    if(!src->read_buf){
        GST_ERROR_OBJECT(src, "Could not allocate reading buffer");
        return FALSE;
    }

    /* 设置TIME格式的segment来匹配视频处理元素的期望 */
    GstSegment *segment = &GST_BASE_SRC(src)->segment;
    gst_segment_init(segment, GST_FORMAT_TIME);
    segment->start = 0;
    segment->stop = GST_CLOCK_TIME_NONE;  /* 未知时长 */
    segment->time = 0;
    segment->position = 0;
    
    GST_INFO_OBJECT(src, "Initialized TIME segment for video compatibility");

    /* Chain up to parent */
    return GST_BASE_SRC_CLASS(bin_file_src_parent_class)->start(basesrc);
}

static gboolean bin_file_src_stop(GstBaseSrc *basesrc) {
    BinFileSrc *src = MSF_BIN_FILE_SRC(basesrc);
    
    if (src->file) {
        fclose(src->file);
        src->file = NULL;
    }
    // Release reading buf
    if(src->read_buf){
        gst_buffer_unref(src->read_buf);
        src->read_buf = NULL;
    }

    src->file_size = 0;
    src->is_eos = FALSE;
    
    /* Clean up format factory */
    if (src->factory_handle) {
        format_factory_destroy(src->factory_handle);
        src->factory_handle = NULL;
    }
    
    GST_INFO_OBJECT(src, "Stopped binary file source");
    
    /* Chain up to parent */
    return GST_BASE_SRC_CLASS(bin_file_src_parent_class)->stop(basesrc);
}

static GstFlowReturn bin_file_src_create(GstPushSrc *pushsrc, GstBuffer **buf) {
    BinFileSrc *src = MSF_BIN_FILE_SRC(pushsrc);
    RsRawSrc *rsrawsrc = RS_RAW_SRC(src);
    GstMapInfo map;
    gsize bytes_read = 0;
    gint64 seek_position;
    RsImageMeta *meta;
    /* Check for EOS */
    if (src->is_eos) {
        GST_INFO_OBJECT(src, "Reached end of file");
        return GST_FLOW_EOS;
    }
    
    /* Use format factory to process data if available */
    if (src->factory_handle) {
        /* Read raw data block */
        seek_position = (src->has_header ? src->header_size : 0) + src->current_offset;
        if (fseek(src->file, seek_position, SEEK_SET) != 0) {
            GST_ERROR_OBJECT(src, "Failed to seek to position %lld", 
                            (long long)seek_position);
            return GST_FLOW_ERROR;
        }
        
        /* Read data into temporary buffer */
        guint8 *temp_data = g_malloc(src->each_block_size);
        bytes_read = fread(temp_data, 1, src->each_block_size, src->file);
        
        if (bytes_read == 0) {
            GST_INFO_OBJECT(src, "Reached end of file");
            src->is_eos = TRUE;
            g_free(temp_data);
            return GST_FLOW_EOS;
        }
        
        /* Process data through format factory */
        GstCaps *caps = gst_caps_ref(src->cached_caps);
        *buf = format_factory_process_data(src->factory_handle, temp_data, bytes_read, caps);
        g_free(temp_data);
        gst_caps_unref(caps);
        
        if (!*buf) {
            GST_ERROR_OBJECT(src, "Format factory failed to process data");
            return GST_FLOW_ERROR;
        }
    } else {
        /* Fallback: direct data read */
        *buf = gst_buffer_new_allocate(NULL, src->each_block_size, NULL);
        if (!gst_buffer_map(*buf, &map, GST_MAP_WRITE)) {
            GST_ERROR_OBJECT(src, "Failed to map buffer");
            gst_buffer_unref(*buf);
            return GST_FLOW_ERROR;
        }
        
        /* Seek to data position */
        seek_position = (src->has_header ? src->header_size : 0) + src->current_offset;
        if (fseek(src->file, seek_position, SEEK_SET) != 0) {
            GST_ERROR_OBJECT(src, "Failed to seek to position %lld", 
                            (long long)seek_position);
            gst_buffer_unmap(*buf, &map);
            gst_buffer_unref(*buf);
            return GST_FLOW_ERROR;
        }
        
        /* Read data */
        bytes_read = fread(map.data, 1, src->each_block_size, src->file);
        if (bytes_read == 0) {
            GST_INFO_OBJECT(src, "Reached end of file during read");
            src->is_eos = TRUE;
            gst_buffer_unmap(*buf, &map);
            gst_buffer_unref(*buf);
            return GST_FLOW_EOS;
        }
        
        gst_buffer_unmap(*buf, &map);
        
        /* Resize buffer to actual bytes read */
        if (bytes_read < src->each_block_size) {
            gst_buffer_resize(*buf, 0, bytes_read);
        }
    }
    
    /* 让 GstBaseSrc 自动处理 segment 事件，不手动发送 */
    /* 获取帧号用于时间戳计算 */
    guint64 frame_num = rs_raw_src_get_frame_number(rsrawsrc);
    
    /* 恢复为不设置 PTS/DTS/DURATION（保持 NONE），仅依赖 segment/do-timestamp 等外部机制 */
    GST_BUFFER_PTS(*buf) = GST_CLOCK_TIME_NONE;
    GST_BUFFER_DTS(*buf) = GST_CLOCK_TIME_NONE;
    GST_BUFFER_DURATION(*buf) = GST_CLOCK_TIME_NONE;
    
    /* 设置缓冲区偏移量信息 - 对于图像帧，使用帧序号作为偏移量 */
    GST_BUFFER_OFFSET(*buf) = frame_num;        /* 当前帧序号 */
    GST_BUFFER_OFFSET_END(*buf) = frame_num + 1; /* 下一帧序号 */

    /* Add metadata */
    meta = gst_buffer_add_rs_image_meta(*buf, rs_raw_src_get_width(rsrawsrc), 
                                       rs_raw_src_get_height(rsrawsrc), rs_raw_src_get_band_count(rsrawsrc));
    if (meta) {
        GstClockTime frame_duration = GST_SECOND / 30;  /* 假设30fps */
        GstClockTime timestamp = frame_num * frame_duration;
        meta->base_meta.timestamp = timestamp;  /* 使用计算的时间戳 */
        meta->base_meta.sequence_number = frame_num;
        bin_file_src_read_metadata(rsrawsrc, meta);
    }
    
    /* Update reading position */
    src->current_offset += src->stride_offset;
    rs_raw_src_increment_frame_number(rsrawsrc);
    
    GST_DEBUG_OBJECT(src, "Created buffer with %zu bytes at offset %lld (frame %llu)", 
                    bytes_read, (long long)(src->current_offset - src->stride_offset), (unsigned long long)frame_num);
    
    return GST_FLOW_OK;
}

/* Plugin entry point moved to plugin_init.cpp */
// static gboolean plugin_init(GstPlugin *plugin) {
//     return gst_element_register(plugin, "msfsrc", GST_RANK_NONE,
//                                GST_TYPE_BIN_FILE_SRC);
// }

// GST_PLUGIN_DEFINE(GST_VERSION_MAJOR,
//                   GST_VERSION_MINOR,
//                   msfsrc,
//                   "Binary file source for remote sensing data",
//                   plugin_init,
//                   "1.0",
//                   "LGPL",
//                   "MSF",
//                   "http://msf-project.org/")
