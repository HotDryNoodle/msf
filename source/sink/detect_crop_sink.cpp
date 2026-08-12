/* MSF Detect Crop Sink Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "detect_crop_sink.hpp"

#include <gst/video/video.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <experimental/filesystem>
#include <iomanip>
#include <sstream>
#include <string>

#include <opencv2/opencv.hpp>

#include "meta/meta_detect.hpp"
#include "meta/meta_factory.hpp"
#include "meta/meta_infer_timing.hpp"

namespace fs = std::experimental::filesystem;

GST_DEBUG_CATEGORY_STATIC(detect_crop_sink_debug);
#define GST_CAT_DEFAULT detect_crop_sink_debug

enum {
    PROP_0,
    PROP_OUTPUT_DIRECTORY,
    PROP_LOG_FILE,
    PROP_IMAGE_FORMAT,
    N_PROPERTIES
};

#define DEFAULT_OUTPUT_DIRECTORY "res"
#define DEFAULT_LOG_FILE "infer_timing.log"
#define DEFAULT_IMAGE_FORMAT "png"

struct DetectCropSinkPrivate {
    gchar*   output_directory;
    gchar*   log_file;
    gchar*   image_format;
    FILE*    log_fp;
    guint64  frame_count;
    guint64  total_crops_saved;
    gboolean is_started;
};

static DetectCropSinkPrivate* get_private(DetectCropSink* sink) {
    static GQuark private_quark =
        g_quark_from_static_string("detect-crop-sink-private");
    return static_cast<DetectCropSinkPrivate*>(
        g_object_get_qdata(G_OBJECT(sink), private_quark));
}

static void free_private(gpointer data) {
    DetectCropSinkPrivate* priv = static_cast<DetectCropSinkPrivate*>(data);
    g_free(priv->output_directory);
    g_free(priv->log_file);
    g_free(priv->image_format);
    g_free(priv);
}

static void create_private_safe(DetectCropSink* sink) {
    static GQuark private_quark =
        g_quark_from_static_string("detect-crop-sink-private");
    DetectCropSinkPrivate* priv = g_new0(DetectCropSinkPrivate, 1);
    priv->output_directory  = g_strdup(DEFAULT_OUTPUT_DIRECTORY);
    priv->log_file          = g_strdup(DEFAULT_LOG_FILE);
    priv->image_format      = g_strdup(DEFAULT_IMAGE_FORMAT);
    priv->log_fp            = nullptr;
    priv->frame_count       = 0;
    priv->total_crops_saved = 0;
    priv->is_started        = FALSE;
    g_object_set_qdata_full(G_OBJECT(sink), private_quark, priv, free_private);
}

static void detect_crop_sink_set_property(GObject* object, guint prop_id,
                                          const GValue* value,
                                          GParamSpec* pspec);
static void detect_crop_sink_get_property(GObject* object, guint prop_id,
                                          GValue* value, GParamSpec* pspec);
static gboolean detect_crop_sink_start(GstBaseSink* sink);
static gboolean detect_crop_sink_stop(GstBaseSink* sink);
static GstFlowReturn detect_crop_sink_render(GstBaseSink* sink,
                                             GstBuffer* buffer);

static bool MapBufferToMat(GstBaseSink* basesink, GstBuffer* buffer,
                           cv::Mat& image) {
    GstCaps* caps = gst_pad_get_current_caps(GST_BASE_SINK_PAD(basesink));
    if (!caps) {
        return false;
    }

    GstVideoInfo info;
    bool         info_ok = gst_video_info_from_caps(&info, caps);
    gst_caps_unref(caps);
    if (!info_ok) {
        return false;
    }

    GstVideoFrame frame;
    if (!gst_video_frame_map(&frame, &info, buffer, GST_MAP_READ)) {
        return false;
    }

    int            width  = GST_VIDEO_FRAME_WIDTH(&frame);
    int            height = GST_VIDEO_FRAME_HEIGHT(&frame);
    GstVideoFormat fmt    = GST_VIDEO_FRAME_FORMAT(&frame);

    switch (fmt) {
        case GST_VIDEO_FORMAT_RGB: {
            cv::Mat rgb(height, width, CV_8UC3,
                        GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                        GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
            cv::cvtColor(rgb, image, cv::COLOR_RGB2BGR);
            break;
        }
        case GST_VIDEO_FORMAT_BGR: {
            image = cv::Mat(height, width, CV_8UC3,
                            GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                            GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
            break;
        }
        case GST_VIDEO_FORMAT_GRAY8: {
            image = cv::Mat(height, width, CV_8UC1,
                            GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                            GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
            break;
        }
        default:
            gst_video_frame_unmap(&frame);
            return false;
    }

    gst_video_frame_unmap(&frame);
    return !image.empty();
}

G_DEFINE_TYPE_WITH_CODE(
    DetectCropSink, detect_crop_sink, GST_TYPE_BASE_SINK,
    GST_DEBUG_CATEGORY_INIT(detect_crop_sink_debug, "detectcropsink", 0,
                            "Detect Crop Sink"))

static void detect_crop_sink_class_init(DetectCropSinkClass* klass) {
    GObjectClass*     gobject_class  = G_OBJECT_CLASS(klass);
    GstElementClass*  element_class  = GST_ELEMENT_CLASS(klass);
    GstBaseSinkClass* basesink_class = GST_BASE_SINK_CLASS(klass);

    gobject_class->set_property = detect_crop_sink_set_property;
    gobject_class->get_property = detect_crop_sink_get_property;

    g_object_class_install_property(
        gobject_class, PROP_OUTPUT_DIRECTORY,
        g_param_spec_string(
            "output-directory", "Output Directory",
            "Root directory for crop images and timing log",
            DEFAULT_OUTPUT_DIRECTORY,
            (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS)));

    g_object_class_install_property(
        gobject_class, PROP_LOG_FILE,
        g_param_spec_string(
            "log-file", "Log File",
            "Infer timing log file name relative to output-directory",
            DEFAULT_LOG_FILE,
            (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS)));

    g_object_class_install_property(
        gobject_class, PROP_IMAGE_FORMAT,
        g_param_spec_string(
            "image-format", "Image Format",
            "Crop image format: png or jpg", DEFAULT_IMAGE_FORMAT,
            (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS)));

    gst_element_class_set_static_metadata(
        element_class, "Detect Crop Sink", "Sink/File",
        "Saves detection crops and Lynxi infer timing log", "MSF Project");

    static GstStaticPadTemplate sink_template = GST_STATIC_PAD_TEMPLATE(
        "sink", GST_PAD_SINK, GST_PAD_ALWAYS,
        GST_STATIC_CAPS("video/x-raw, format=(string){GRAY8, RGB, BGR}, "
                        "width=[1,MAX], height=[1,MAX]"));

    gst_element_class_add_static_pad_template(element_class, &sink_template);

    basesink_class->start  = GST_DEBUG_FUNCPTR(detect_crop_sink_start);
    basesink_class->stop   = GST_DEBUG_FUNCPTR(detect_crop_sink_stop);
    basesink_class->render = GST_DEBUG_FUNCPTR(detect_crop_sink_render);
}

static void detect_crop_sink_init(DetectCropSink* sink) {
    create_private_safe(sink);
}

static void detect_crop_sink_set_property(GObject* object, guint prop_id,
                                          const GValue* value,
                                          GParamSpec* pspec) {
    DetectCropSinkPrivate* priv = get_private(GST_DETECT_CROP_SINK(object));

    switch (prop_id) {
        case PROP_OUTPUT_DIRECTORY:
            g_free(priv->output_directory);
            priv->output_directory = g_value_dup_string(value);
            break;
        case PROP_LOG_FILE:
            g_free(priv->log_file);
            priv->log_file = g_value_dup_string(value);
            break;
        case PROP_IMAGE_FORMAT:
            g_free(priv->image_format);
            priv->image_format = g_value_dup_string(value);
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static void detect_crop_sink_get_property(GObject* object, guint prop_id,
                                          GValue* value, GParamSpec* pspec) {
    DetectCropSinkPrivate* priv = get_private(GST_DETECT_CROP_SINK(object));

    switch (prop_id) {
        case PROP_OUTPUT_DIRECTORY:
            g_value_set_string(value, priv->output_directory);
            break;
        case PROP_LOG_FILE:
            g_value_set_string(value, priv->log_file);
            break;
        case PROP_IMAGE_FORMAT:
            g_value_set_string(value, priv->image_format);
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static gboolean detect_crop_sink_start(GstBaseSink* basesink) {
    DetectCropSink*        sink = GST_DETECT_CROP_SINK(basesink);
    DetectCropSinkPrivate* priv = get_private(sink);

    fs::path output_root(priv->output_directory);
    fs::path crops_dir = output_root / "crops";
    fs::path log_path  = output_root / priv->log_file;

    try {
        fs::create_directories(crops_dir);
    } catch (const fs::filesystem_error& e) {
        GST_ERROR_OBJECT(sink, "Failed to create output directories: %s",
                         e.what());
        return FALSE;
    }

    priv->log_fp = fopen(log_path.string().c_str(), "w");
    if (!priv->log_fp) {
        GST_ERROR_OBJECT(sink, "Failed to open log file: %s",
                         log_path.string().c_str());
        return FALSE;
    }

    priv->frame_count       = 0;
    priv->total_crops_saved = 0;
    priv->is_started        = TRUE;

    time_t now = time(nullptr);
    fprintf(priv->log_fp, "=================================================\n");
    fprintf(priv->log_fp, "MSF DetectCropSink Infer Timing Log\n");
    fprintf(priv->log_fp, "Started at: %s", ctime(&now));
    fprintf(priv->log_fp, "Output directory: %s\n",
            output_root.string().c_str());
    fprintf(priv->log_fp, "=================================================\n\n");
    fflush(priv->log_fp);

    GST_INFO_OBJECT(sink, "DetectCropSink started, output=%s",
                    output_root.string().c_str());
    return TRUE;
}

static gboolean detect_crop_sink_stop(GstBaseSink* basesink) {
    DetectCropSink*        sink = GST_DETECT_CROP_SINK(basesink);
    DetectCropSinkPrivate* priv = get_private(sink);

    if (priv->log_fp) {
        fprintf(priv->log_fp,
                "\n=================================================\n");
        fprintf(priv->log_fp, "Total frames processed: %llu\n",
                (unsigned long long)priv->frame_count);
        fprintf(priv->log_fp, "Total crops saved: %llu\n",
                (unsigned long long)priv->total_crops_saved);
        fprintf(priv->log_fp,
                "=================================================\n");
        fflush(priv->log_fp);
        fclose(priv->log_fp);
        priv->log_fp = nullptr;
    }

    priv->is_started = FALSE;
    return TRUE;
}

static GstFlowReturn detect_crop_sink_render(GstBaseSink* basesink,
                                           GstBuffer* buffer) {
    DetectCropSink*        sink = GST_DETECT_CROP_SINK(basesink);
    DetectCropSinkPrivate* priv = get_private(sink);

    if (!priv->log_fp) {
        GST_ERROR_OBJECT(sink, "Log file not opened");
        return GST_FLOW_ERROR;
    }

    priv->frame_count++;

    cv::Mat image;
    if (!MapBufferToMat(basesink, buffer, image)) {
        GST_WARNING_OBJECT(sink, "Failed to map buffer to image");
        return GST_FLOW_OK;
    }

    const int img_w = image.cols;
    const int img_h = image.rows;

    auto detect_meta =
        msf::MetaFactory::GetMetaFromBuffer<msf::MetaDetectImpl>(buffer);

    size_t detect_count = 0;
    guint  crops_saved  = 0;

    fs::path    crops_dir = fs::path(priv->output_directory) / "crops";
    std::string ext       = priv->image_format ? priv->image_format : "png";
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    if (ext != "jpg" && ext != "jpeg" && ext != "png") {
        ext = "png";
    }
    if (ext == "jpeg") {
        ext = "jpg";
    }

    if (detect_meta.has_value()) {
        const auto& det = detect_meta.value();
        detect_count    = det.detect_count;

        for (size_t i = 0; i < det.detects.size(); ++i) {
            const auto& d = det.detects[i];
            int x = static_cast<int>(std::round(d.bbox[0]));
            int y = static_cast<int>(std::round(d.bbox[1]));
            int w = static_cast<int>(std::round(d.bbox[2]));
            int h = static_cast<int>(std::round(d.bbox[3]));
            x = std::max(0, std::min(x, img_w - 1));
            y = std::max(0, std::min(y, img_h - 1));
            if (w <= 0 || h <= 0) {
                continue;
            }
            if (x + w > img_w) {
                w = img_w - x;
            }
            if (y + h > img_h) {
                h = img_h - y;
            }
            if (w <= 1 || h <= 1) {
                continue;
            }

            cv::Mat crop = image(cv::Rect(x, y, w, h)).clone();

            std::ostringstream fname;
            fname << "frame" << std::setw(4) << std::setfill('0')
                  << priv->frame_count << "_det" << i << "_cls" << d.class_id
                  << "_conf" << std::fixed << std::setprecision(2)
                  << d.confidence << "." << ext;

            fs::path dest_path = crops_dir / fname.str();
            try {
                if (cv::imwrite(dest_path.string(), crop)) {
                    crops_saved++;
                    priv->total_crops_saved++;
                } else {
                    GST_WARNING_OBJECT(sink, "cv::imwrite failed for %s",
                                       dest_path.string().c_str());
                }
            } catch (const std::exception& e) {
                GST_WARNING_OBJECT(sink, "Failed to save crop %s: %s",
                                   dest_path.string().c_str(), e.what());
            }
        }
    }

    double   infer_ms   = 0.0;
    uint64_t tile_count = 0;
    auto timing_meta =
        msf::MetaFactory::GetMetaFromBuffer<msf::MetaInferTimingImpl>(buffer);
    if (timing_meta.has_value()) {
        infer_ms   = timing_meta->infer_ms;
        tile_count = timing_meta->tile_count;
    }

    fprintf(priv->log_fp,
            "frame=%llu pts=%" GST_TIME_FORMAT
            " infer_ms=%.3f tile_count=%llu detect_count=%zu crops_saved=%u\n",
            (unsigned long long)priv->frame_count,
            GST_TIME_ARGS(GST_BUFFER_PTS(buffer)), infer_ms,
            (unsigned long long)tile_count, detect_count, crops_saved);
    fflush(priv->log_fp);

    return GST_FLOW_OK;
}
