/* MSF Class File Sink Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "class_file_sink.hpp"

#include <gst/video/video.h>

#include <algorithm>
#include <filesystem>
#include <opencv2/opencv.hpp>

#include "meta_classification.hpp"
#include "meta_factory.hpp"
#include "meta_image_dir.hpp"

namespace fs = std::filesystem;

GST_DEBUG_CATEGORY_STATIC(class_file_sink_debug);
#define GST_CAT_DEFAULT class_file_sink_debug

/* Properties */
enum { PROP_0, PROP_OUTPUT_DIRECTORY, PROP_PRESERVE_PATH, PROP_WRITE_BUFFER };

#define DEFAULT_OUTPUT_DIRECTORY "output"
#define DEFAULT_PRESERVE_PATH FALSE
#define DEFAULT_WRITE_BUFFER FALSE

/* Private impl */
struct ClassFileSinkPrivate {
    gchar   *output_directory;
    gboolean preserve_path;
    gboolean write_buffer;
};

static ClassFileSinkPrivate *get_private(ClassFileSink *sink) {
    static GQuark private_quark =
        g_quark_from_static_string("class-file-sink-private");
    return static_cast<ClassFileSinkPrivate *>(
        g_object_get_qdata(G_OBJECT(sink), private_quark));
}

static void free_private(gpointer data) {
    ClassFileSinkPrivate *priv = (ClassFileSinkPrivate *)data;
    g_free(priv->output_directory);
    g_free(priv);
}

static void create_private_safe(ClassFileSink *sink) {
    static GQuark private_quark =
        g_quark_from_static_string("class-file-sink-private");
    ClassFileSinkPrivate *priv = g_new0(ClassFileSinkPrivate, 1);
    priv->output_directory     = g_strdup(DEFAULT_OUTPUT_DIRECTORY);
    priv->preserve_path        = DEFAULT_PRESERVE_PATH;
    priv->write_buffer         = DEFAULT_WRITE_BUFFER;
    g_object_set_qdata_full(G_OBJECT(sink), private_quark, priv, free_private);
}

/* Forward declarations */
static void          class_file_sink_set_property(GObject      *object,
                                                  guint         prop_id,
                                                  const GValue *value,
                                                  GParamSpec   *pspec);
static void          class_file_sink_get_property(GObject    *object,
                                                  guint       prop_id,
                                                  GValue     *value,
                                                  GParamSpec *pspec);
static GstFlowReturn class_file_sink_render(GstBaseSink *sink,
                                            GstBuffer   *buffer);
static bool          write_buffer_to_file(GstBaseSink    *sink,
                                          GstBuffer      *buffer,
                                          const fs::path &dest_path);

G_DEFINE_TYPE_WITH_CODE(ClassFileSink,
                        class_file_sink,
                        GST_TYPE_BASE_SINK,
                        GST_DEBUG_CATEGORY_INIT(class_file_sink_debug,
                                                "classfilesink",
                                                0,
                                                "Class File Sink"))

static void class_file_sink_class_init(ClassFileSinkClass *klass) {
    GObjectClass     *gobject_class  = G_OBJECT_CLASS(klass);
    GstElementClass  *element_class  = GST_ELEMENT_CLASS(klass);
    GstBaseSinkClass *basesink_class = GST_BASE_SINK_CLASS(klass);

    gobject_class->set_property = class_file_sink_set_property;
    gobject_class->get_property = class_file_sink_get_property;

    g_object_class_install_property(
        gobject_class, PROP_OUTPUT_DIRECTORY,
        g_param_spec_string(
            "output-directory", "Output Directory",
            "Directory to save classified images", DEFAULT_OUTPUT_DIRECTORY,
            (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS)));

    g_object_class_install_property(
        gobject_class, PROP_PRESERVE_PATH,
        g_param_spec_boolean(
            "preserve-path", "Preserve Path",
            "Preserve relative path structure", DEFAULT_PRESERVE_PATH,
            (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS)));

    g_object_class_install_property(
        gobject_class, PROP_WRITE_BUFFER,
        g_param_spec_boolean(
            "write-buffer", "Write Buffer",
            "If true, write incoming GstBuffer image data to file; otherwise "
            "copy source file",
            DEFAULT_WRITE_BUFFER,
            (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS)));

    gst_element_class_set_static_metadata(
        element_class, "Class File Sink", "Sink/File",
        "Saves images to class folders", "MSF Project");

    static GstStaticPadTemplate sink_template = GST_STATIC_PAD_TEMPLATE(
        "sink", GST_PAD_SINK, GST_PAD_ALWAYS,
        GST_STATIC_CAPS("video/x-raw, format=(string){GRAY8, RGB, BGR}, "
                        "width=[1,MAX], height=[1,MAX]"));

    gst_element_class_add_static_pad_template(element_class, &sink_template);

    basesink_class->render = GST_DEBUG_FUNCPTR(class_file_sink_render);
}

static void class_file_sink_init(ClassFileSink *sink) {
    create_private_safe(sink);
}

static void class_file_sink_set_property(GObject      *object,
                                         guint         prop_id,
                                         const GValue *value,
                                         GParamSpec   *pspec) {
    ClassFileSink        *sink = GST_CLASS_FILE_SINK(object);
    ClassFileSinkPrivate *priv = get_private(sink);

    switch (prop_id) {
        case PROP_OUTPUT_DIRECTORY:
            g_free(priv->output_directory);
            priv->output_directory = g_value_dup_string(value);
            break;
        case PROP_PRESERVE_PATH:
            priv->preserve_path = g_value_get_boolean(value);
            break;
        case PROP_WRITE_BUFFER:
            priv->write_buffer = g_value_get_boolean(value);
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static void class_file_sink_get_property(GObject    *object,
                                         guint       prop_id,
                                         GValue     *value,
                                         GParamSpec *pspec) {
    ClassFileSink        *sink = GST_CLASS_FILE_SINK(object);
    ClassFileSinkPrivate *priv = get_private(sink);

    switch (prop_id) {
        case PROP_OUTPUT_DIRECTORY:
            g_value_set_string(value, priv->output_directory);
            break;
        case PROP_PRESERVE_PATH:
            g_value_set_boolean(value, priv->preserve_path);
            break;
        case PROP_WRITE_BUFFER:
            g_value_set_boolean(value, priv->write_buffer);
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static GstFlowReturn class_file_sink_render(GstBaseSink *basesink,
                                            GstBuffer   *buffer) {
    ClassFileSink        *sink = GST_CLASS_FILE_SINK(basesink);
    ClassFileSinkPrivate *priv = get_private(sink);

    // Get Metas
    auto img_meta =
        msf::MetaFactory::GetMetaFromBuffer<msf::MetaImageDirImpl>(buffer);
    auto cls_meta =
        msf::MetaFactory::GetMetaFromBuffer<msf::MetaClassificationImpl>(
            buffer);
    if (!img_meta) {
        GST_WARNING_OBJECT(sink, "Missing ImageDirMeta, skipping");
        return GST_FLOW_OK;
    }
    if (!cls_meta) {
        GST_WARNING_OBJECT(sink, "Missing ClassificationMeta, skipping");
    }
    std::string label = cls_meta ? cls_meta->label : "unknown";

    fs::path output_root(priv->output_directory);
    std::replace(label.begin(), label.end(), ' ', '_');
    fs::path class_dir = output_root / label;

    fs::path dest_path;
    if (priv->preserve_path && !img_meta->rel_path.empty()) {
        dest_path = class_dir / img_meta->rel_path;
    }
    else {
        fs::path src_p(img_meta->file_path);
        dest_path = class_dir / src_p.filename();
    }

    // Create directories
    try {
        fs::create_directories(dest_path.parent_path());
    } catch (const fs::filesystem_error &e) {
        GST_ERROR_OBJECT(sink, "Failed to create directories: %s", e.what());
        return GST_FLOW_ERROR;
    }

    bool write_ok = false;
    if (priv->write_buffer) {
        write_ok = write_buffer_to_file(basesink, buffer, dest_path);
        if (!write_ok) {
            GST_WARNING_OBJECT(
                sink, "Write-buffer failed, falling back to copy file.");
        }
    }

    if (!write_ok) {
        try {
            // Use copy_options::overwrite_existing to act like 'cp'
            fs::copy_file(img_meta->file_path, dest_path,
                          fs::copy_options::overwrite_existing);
        } catch (const fs::filesystem_error &e) {
            GST_ERROR_OBJECT(sink, "Failed to copy file: %s", e.what());
            // Don't fail flow, just error log
        }
    }

    return GST_FLOW_OK;
}

static bool write_buffer_to_file(GstBaseSink    *basesink,
                                 GstBuffer      *buffer,
                                 const fs::path &dest_path) {
    GstCaps *caps = gst_pad_get_current_caps(GST_BASE_SINK_PAD(basesink));
    if (caps == nullptr) {
        GST_WARNING_OBJECT(basesink,
                           "No caps on sink pad, cannot write buffer");
        return false;
    }

    GstVideoInfo info;
    bool         info_ok = gst_video_info_from_caps(&info, caps);
    gst_caps_unref(caps);
    if (!info_ok) {
        GST_WARNING_OBJECT(basesink, "Failed to parse video info from caps");
        return false;
    }

    GstVideoFrame frame;
    if (!gst_video_frame_map(&frame, &info, buffer, GST_MAP_READ)) {
        GST_WARNING_OBJECT(basesink, "Failed to map video frame");
        return false;
    }

    int            width  = GST_VIDEO_FRAME_WIDTH(&frame);
    int            height = GST_VIDEO_FRAME_HEIGHT(&frame);
    GstVideoFormat fmt    = GST_VIDEO_FRAME_FORMAT(&frame);

    cv::Mat image;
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
                            GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0))
                        .clone();
            break;
        }
        case GST_VIDEO_FORMAT_GRAY8: {
            image = cv::Mat(height, width, CV_8UC1,
                            GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                            GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0))
                        .clone();
            break;
        }
        default: {
            GST_WARNING_OBJECT(basesink, "Unsupported format for write-buffer");
            gst_video_frame_unmap(&frame);
            return false;
        }
    }

    gst_video_frame_unmap(&frame);

    try {
        fs::create_directories(dest_path.parent_path());
        if (!cv::imwrite(dest_path.string(), image)) {
            GST_WARNING_OBJECT(basesink, "cv::imwrite failed for %s",
                               dest_path.c_str());
            return false;
        }
        GST_INFO_OBJECT(basesink, "Buffer written to %s", dest_path.c_str());
        return true;
    } catch (const std::exception &e) {
        GST_ERROR_OBJECT(basesink, "Failed to write buffer to %s: %s",
                         dest_path.c_str(), e.what());
        return false;
    }
}
