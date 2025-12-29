/* MSF MetaChecker Sink Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "meta_checker_sink.hpp"
#include <time.h>
#include <string>

#include "meta/meta_tracking_impl.hpp"
#include "meta/meta_rs_image_impl.hpp"
#include "meta/meta_cdg00_impl.hpp"
#include "meta/meta_image_dir.hpp"
#include "meta/meta_factory.hpp"

GST_DEBUG_CATEGORY_STATIC(meta_checker_sink_debug);
#define GST_CAT_DEFAULT meta_checker_sink_debug

/* Property IDs */
enum {
    PROP_0,
    PROP_OUTPUT_FILE,
    PROP_APPEND_MODE,
    N_PROPERTIES
};

/* Default values */
#define DEFAULT_OUTPUT_FILE "meta_output.txt"
#define DEFAULT_APPEND_MODE FALSE

/* Pad templates */
static GstStaticPadTemplate sink_template = GST_STATIC_PAD_TEMPLATE(
    "sink",
    GST_PAD_SINK,
    GST_PAD_ALWAYS,
    GST_STATIC_CAPS("video/x-raw, "
                    "format=(string){GRAY8, RGB, BGR, RGBA, BGRA}, "
                    "width=(int)[1,MAX], "
                    "height=(int)[1,MAX], "
                    "framerate=(fraction)[0/1,MAX]")
);

/* Forward declarations */
static void meta_checker_sink_set_property(GObject *object, guint prop_id,
                                           const GValue *value, GParamSpec *pspec);
static void meta_checker_sink_get_property(GObject *object, guint prop_id,
                                           GValue *value, GParamSpec *pspec);
static void meta_checker_sink_finalize(GObject *object);

static gboolean meta_checker_sink_start(GstBaseSink *sink);
static gboolean meta_checker_sink_stop(GstBaseSink *sink);
static GstFlowReturn meta_checker_sink_render(GstBaseSink *sink, GstBuffer *buffer);

/* Class structure */
struct _MetaCheckerSinkClass {
    GstBaseSinkClass parent_class;
};

/* Type registration */
G_DEFINE_TYPE(MetaCheckerSink, meta_checker_sink, GST_TYPE_BASE_SINK)

/* Class initialization */
static void meta_checker_sink_class_init(MetaCheckerSinkClass *klass) {
    GObjectClass *gobject_class = G_OBJECT_CLASS(klass);
    GstElementClass *element_class = GST_ELEMENT_CLASS(klass);
    GstBaseSinkClass *basesink_class = GST_BASE_SINK_CLASS(klass);
    
    gobject_class->set_property = meta_checker_sink_set_property;
    gobject_class->get_property = meta_checker_sink_get_property;
    gobject_class->finalize = meta_checker_sink_finalize;
    
    basesink_class->start = GST_DEBUG_FUNCPTR(meta_checker_sink_start);
    basesink_class->stop = GST_DEBUG_FUNCPTR(meta_checker_sink_stop);
    basesink_class->render = GST_DEBUG_FUNCPTR(meta_checker_sink_render);
    
    /* Install properties */
    g_object_class_install_property(gobject_class, PROP_OUTPUT_FILE,
        g_param_spec_string("output-file", "Output File",
            "Path to output file for meta information",
            DEFAULT_OUTPUT_FILE,
            (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS)));
    
    g_object_class_install_property(gobject_class, PROP_APPEND_MODE,
        g_param_spec_boolean("append-mode", "Append Mode",
            "Append to existing file instead of overwriting",
            DEFAULT_APPEND_MODE,
            (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS)));
    
    /* Set metadata */
    gst_element_class_set_static_metadata(element_class,
        "MSF Meta Checker Sink",
        "Sink/Debug",
        "Checks and logs all metadata attached to buffers",
        "MSF Project");
    
    gst_element_class_add_static_pad_template(element_class, &sink_template);
    
    GST_DEBUG_CATEGORY_INIT(meta_checker_sink_debug, "metacheckersink", 0,
                           "MSF Meta Checker Sink");
}

/* Instance initialization */
static void meta_checker_sink_init(MetaCheckerSink *sink) {
    sink->output_file = g_strdup(DEFAULT_OUTPUT_FILE);
    sink->append_mode = DEFAULT_APPEND_MODE;
    sink->file = NULL;
    sink->frame_count = 0;
    sink->is_started = FALSE;
}

/* Property setters/getters */
static void meta_checker_sink_set_property(GObject *object, guint prop_id,
                                           const GValue *value, GParamSpec *pspec) {
    MetaCheckerSink *sink = MSF_META_CHECKER_SINK(object);
    
    switch (prop_id) {
        case PROP_OUTPUT_FILE:
            g_free(sink->output_file);
            sink->output_file = g_value_dup_string(value);
            break;
        case PROP_APPEND_MODE:
            sink->append_mode = g_value_get_boolean(value);
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static void meta_checker_sink_get_property(GObject *object, guint prop_id,
                                           GValue *value, GParamSpec *pspec) {
    MetaCheckerSink *sink = MSF_META_CHECKER_SINK(object);
    
    switch (prop_id) {
        case PROP_OUTPUT_FILE:
            g_value_set_string(value, sink->output_file);
            break;
        case PROP_APPEND_MODE:
            g_value_set_boolean(value, sink->append_mode);
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

/* Finalization */
static void meta_checker_sink_finalize(GObject *object) {
    MetaCheckerSink *sink = MSF_META_CHECKER_SINK(object);
    
    g_free(sink->output_file);
    
    G_OBJECT_CLASS(meta_checker_sink_parent_class)->finalize(object);
}

/* Start - open file */
static gboolean meta_checker_sink_start(GstBaseSink *basesink) {
    MetaCheckerSink *sink = MSF_META_CHECKER_SINK(basesink);
    
    const char *mode = sink->append_mode ? "a" : "w";
    sink->file = fopen(sink->output_file, mode);
    
    if (!sink->file) {
        GST_ERROR_OBJECT(sink, "Failed to open output file: %s", sink->output_file);
        return FALSE;
    }
    
    sink->frame_count = 0;
    sink->is_started = TRUE;
    
    /* Write header */
    time_t now = time(NULL);
    fprintf(sink->file, "=================================================\n");
    fprintf(sink->file, "MSF Meta Checker Output\n");
    fprintf(sink->file, "Started at: %s", ctime(&now));
    fprintf(sink->file, "Output file: %s\n", sink->output_file);
    fprintf(sink->file, "=================================================\n\n");
    fflush(sink->file);
    
    GST_INFO_OBJECT(sink, "Meta checker started, writing to: %s", sink->output_file);
    
    return TRUE;
}

/* Stop - close file */
static gboolean meta_checker_sink_stop(GstBaseSink *basesink) {
    MetaCheckerSink *sink = MSF_META_CHECKER_SINK(basesink);
    
    if (sink->file) {
        /* Write footer */
        fprintf(sink->file, "\n=================================================\n");
        fprintf(sink->file, "Total frames processed: %llu\n", 
                (unsigned long long)sink->frame_count);
        fprintf(sink->file, "=================================================\n");
        fflush(sink->file);
        
        fclose(sink->file);
        sink->file = NULL;
    }
    
    sink->is_started = FALSE;
    
    GST_INFO_OBJECT(sink, "Meta checker stopped, processed %llu frames",
                   (unsigned long long)sink->frame_count);
    
    return TRUE;
}

/* Helper function to check and print TrackingMeta */
static void check_tracking_meta(MetaCheckerSink *sink, GstBuffer *buffer) {
    auto tracking_meta = msf::MetaFactory::GetMetaFromBuffer<msf::MetaTrackingImpl>(buffer);
    
    if (tracking_meta.has_value()) {
        fprintf(sink->file, "  [TrackingMeta] Found!\n");
        fprintf(sink->file, "    - Tracked count: %zu\n", tracking_meta->tracked_count);
        
        for (size_t i = 0; i < tracking_meta->tracks.size(); ++i) {
            const auto& obj = tracking_meta->tracks[i];
            fprintf(sink->file, "    - Track #%zu:\n", i);
            fprintf(sink->file, "        ID: %d\n", obj.track_id);
            fprintf(sink->file, "        BBox: [%.2f, %.2f, %.2f, %.2f]\n",
                   obj.bbox[0], obj.bbox[1], obj.bbox[2], obj.bbox[3]);
            fprintf(sink->file, "        Confidence: %.3f\n", obj.confidence);
            fprintf(sink->file, "        Class: %d (%s)\n", obj.class_id, obj.class_name);
        }
    } else {
        fprintf(sink->file, "  [TrackingMeta] Not found\n");
    }
}

/* Helper function to check and print RsImageMeta */
static void check_meta_rs_image(MetaCheckerSink *sink, GstBuffer *buffer) {
    auto image_meta = msf::MetaFactory::GetMetaFromBuffer<msf::MetaRsImageImpl>(buffer);
    
    if (image_meta.has_value()) {
        fprintf(sink->file, "  [RsImageMeta] Found!\n");
        fprintf(sink->file, "    - Image size: %ux%u\n", 
               image_meta->width, image_meta->height);
        fprintf(sink->file, "    - Band count: %u\n", image_meta->band_count);
        fprintf(sink->file, "    - Pixel depth: %u bits\n", image_meta->pixel_depth);
        
        if (!image_meta->projection.empty()) {
            fprintf(sink->file, "    - Projection: %s\n", image_meta->projection.c_str());
        }
        
        if (!image_meta->sensor_name.empty()) {
            fprintf(sink->file, "    - Sensor: %s\n", image_meta->sensor_name.c_str());
        }
        
        if (!image_meta->satellite_name.empty()) {
            fprintf(sink->file, "    - Satellite: %s\n", image_meta->satellite_name.c_str());
        }
    } else {
        fprintf(sink->file, "  [RsImageMeta] Not found\n");
    }
}

/* Helper function to check and print cdg00 */
static void check_meta_cdg00(MetaCheckerSink *sink, GstBuffer *buffer) {
    auto image_meta = msf::MetaFactory::GetMetaFromBuffer<msf::MetaCDG00Impl>(buffer);
    
    if (image_meta.has_value()) {
        fprintf(sink->file, "  [CDG00Meta] Found!\n");
        // TODO: print meta
        for (int i = 0; i < 1; ++i) {
            const msf::CDG00Parameter& param = image_meta->params[i];
            fprintf(sink->file, "CDG00Parameter[%d]:\n", i);
            fprintf(sink->file, "  channel_id: 0x%02X\n", param.channel_id);
            fprintf(sink->file, "  strip_num: %u\n", param.strip_num);
            fprintf(sink->file, "  row_num: %u\n", param.row_num);
            fprintf(sink->file, "  time_sync_status: 0x%02X\n", param.time_sync_status);
            fprintf(sink->file, "  camera_time: %u.%06u\n", param.camera_time.sec, param.camera_time.usec);
            fprintf(sink->file, "  expose_time_ns: %u\n", param.expose_time_ns);
            fprintf(sink->file, "  gps_time: week=%u, sec=%u\n", param.gps_time.week, param.gps_time.sec);
            fprintf(sink->file, "  lla: [%f, %f, %f]\n", param.lla[0], param.lla[1], param.lla[2]);
            fprintf(sink->file, "  velocity: [%f, %f, %f]\n", param.velocity[0], param.velocity[1], param.velocity[2]);
            fprintf(sink->file, "  attitude: [%f, %f, %f]\n", param.attitude[0], param.attitude[1], param.attitude[2]);
        }

    } else {
        fprintf(sink->file, "  [CDG00Meta] Not found\n");
    }
}

/* Render - process buffer and log meta information */
static GstFlowReturn meta_checker_sink_render(GstBaseSink *basesink, GstBuffer *buffer) {
    MetaCheckerSink *sink = MSF_META_CHECKER_SINK(basesink);
    
    if (!sink->file) {
        GST_ERROR_OBJECT(sink, "File not opened");
        return GST_FLOW_ERROR;
    }
    
    sink->frame_count++;
    
    /* Write frame header */
    fprintf(sink->file, "--- Frame #%llu ---\n", (unsigned long long)sink->frame_count);
    fprintf(sink->file, "Buffer PTS: %" GST_TIME_FORMAT "\n", 
            GST_TIME_ARGS(GST_BUFFER_PTS(buffer)));
    fprintf(sink->file, "Buffer size: %zu bytes\n", gst_buffer_get_size(buffer));
    fprintf(sink->file, "\nMetadata Information:\n");
    
    /* Check all known meta types */
    check_tracking_meta(sink, buffer);
    check_meta_rs_image(sink, buffer);
    check_meta_cdg00(sink, buffer);
    /* Count all metas using GStreamer iterator */
    gpointer state = NULL;
    GstMeta *meta;
    guint meta_count = 0;
    
    while ((meta = gst_buffer_iterate_meta(buffer, &state))) {
        meta_count++;
    }
    
    fprintf(sink->file, "\nTotal meta count: %u\n", meta_count);
    fprintf(sink->file, "\n");
    
    fflush(sink->file);
    
    return GST_FLOW_OK;
}

