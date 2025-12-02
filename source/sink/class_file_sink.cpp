/* MSF Class File Sink Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "class_file_sink.hpp"
#include "meta_image_dir.hpp"
#include "meta_classification.hpp"
#include "meta_factory.hpp"

#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;

GST_DEBUG_CATEGORY_STATIC(class_file_sink_debug);
#define GST_CAT_DEFAULT class_file_sink_debug

/* Properties */
enum {
    PROP_0,
    PROP_OUTPUT_DIRECTORY,
    PROP_PRESERVE_PATH
};

#define DEFAULT_OUTPUT_DIRECTORY "output"
#define DEFAULT_PRESERVE_PATH FALSE

/* Private impl */
struct ClassFileSinkPrivate {
    gchar *output_directory;
    gboolean preserve_path;
};

static ClassFileSinkPrivate* get_private(ClassFileSink* sink) {
    static GQuark private_quark = g_quark_from_static_string("class-file-sink-private");
    return static_cast<ClassFileSinkPrivate*>(g_object_get_qdata(G_OBJECT(sink), private_quark));
}

// static void create_private(ClassFileSink* sink) {
//     static GQuark private_quark = g_quark_from_static_string("class-file-sink-private");
//     ClassFileSinkPrivate* priv = g_new0(ClassFileSinkPrivate, 1);
//     priv->output_directory = g_strdup(DEFAULT_OUTPUT_DIRECTORY);
//     priv->preserve_path = DEFAULT_PRESERVE_PATH;
//     g_object_set_qdata_full(G_OBJECT(sink), private_quark, priv, (GDestroyNotify)g_free); // Note: g_free handles struct, but string inside needs free.
//     // Actually g_free only frees the struct memory. We need a custom destroyer to free string.
// }

static void free_private(gpointer data) {
    ClassFileSinkPrivate* priv = (ClassFileSinkPrivate*)data;
    g_free(priv->output_directory);
    g_free(priv);
}

static void create_private_safe(ClassFileSink* sink) {
    static GQuark private_quark = g_quark_from_static_string("class-file-sink-private");
    ClassFileSinkPrivate* priv = g_new0(ClassFileSinkPrivate, 1);
    priv->output_directory = g_strdup(DEFAULT_OUTPUT_DIRECTORY);
    priv->preserve_path = DEFAULT_PRESERVE_PATH;
    g_object_set_qdata_full(G_OBJECT(sink), private_quark, priv, free_private);
}


/* Forward declarations */
static void class_file_sink_set_property(GObject *object, guint prop_id, const GValue *value, GParamSpec *pspec);
static void class_file_sink_get_property(GObject *object, guint prop_id, GValue *value, GParamSpec *pspec);
static GstFlowReturn class_file_sink_render(GstBaseSink *sink, GstBuffer *buffer);

G_DEFINE_TYPE_WITH_CODE(ClassFileSink, class_file_sink, GST_TYPE_BASE_SINK,
    GST_DEBUG_CATEGORY_INIT(class_file_sink_debug, "classfilesink", 0, "Class File Sink"))

static void class_file_sink_class_init(ClassFileSinkClass *klass) {
    GObjectClass *gobject_class = G_OBJECT_CLASS(klass);
    GstElementClass *element_class = GST_ELEMENT_CLASS(klass);
    GstBaseSinkClass *basesink_class = GST_BASE_SINK_CLASS(klass);

    gobject_class->set_property = class_file_sink_set_property;
    gobject_class->get_property = class_file_sink_get_property;

    g_object_class_install_property(gobject_class, PROP_OUTPUT_DIRECTORY,
        g_param_spec_string("output-directory", "Output Directory", "Directory to save classified images",
            DEFAULT_OUTPUT_DIRECTORY, (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS)));

    g_object_class_install_property(gobject_class, PROP_PRESERVE_PATH,
        g_param_spec_boolean("preserve-path", "Preserve Path", "Preserve relative path structure",
            DEFAULT_PRESERVE_PATH, (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS)));

    gst_element_class_set_static_metadata(element_class,
        "Class File Sink", "Sink/File", "Saves images to class folders", "MSF Project");

    static GstStaticPadTemplate sink_template = GST_STATIC_PAD_TEMPLATE("sink",
        GST_PAD_SINK, GST_PAD_ALWAYS,
        GST_STATIC_CAPS("video/x-raw, format=(string){GRAY8, RGB}, width=[1,MAX], height=[1,MAX]"));
    
    gst_element_class_add_static_pad_template(element_class, &sink_template);

    basesink_class->render = GST_DEBUG_FUNCPTR(class_file_sink_render);
}

static void class_file_sink_init(ClassFileSink *sink) {
    create_private_safe(sink);
}

static void class_file_sink_set_property(GObject *object, guint prop_id, const GValue *value, GParamSpec *pspec) {
    ClassFileSink *sink = GST_CLASS_FILE_SINK(object);
    ClassFileSinkPrivate *priv = get_private(sink);

    switch (prop_id) {
        case PROP_OUTPUT_DIRECTORY:
            g_free(priv->output_directory);
            priv->output_directory = g_value_dup_string(value);
            break;
        case PROP_PRESERVE_PATH:
            priv->preserve_path = g_value_get_boolean(value);
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static void class_file_sink_get_property(GObject *object, guint prop_id, GValue *value, GParamSpec *pspec) {
    ClassFileSink *sink = GST_CLASS_FILE_SINK(object);
    ClassFileSinkPrivate *priv = get_private(sink);

    switch (prop_id) {
        case PROP_OUTPUT_DIRECTORY:
            g_value_set_string(value, priv->output_directory);
            break;
        case PROP_PRESERVE_PATH:
            g_value_set_boolean(value, priv->preserve_path);
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

static GstFlowReturn class_file_sink_render(GstBaseSink *basesink, GstBuffer *buffer) {
    ClassFileSink *sink = GST_CLASS_FILE_SINK(basesink);
    ClassFileSinkPrivate *priv = get_private(sink);

    // Get Metas
    auto img_meta = msf::MetaFactory::GetMetaFromBuffer<msf::MetaImageDirImpl>(buffer);
    auto cls_meta = msf::MetaFactory::GetMetaFromBuffer<msf::MetaClassificationImpl>(buffer);

    if (!img_meta) {
        GST_WARNING_OBJECT(sink, "Missing ImageDirMeta, skipping");
        return GST_FLOW_OK;
    }
    
    if (!cls_meta) {
        GST_WARNING_OBJECT(sink, "Missing ClassificationMeta, skipping");
        return GST_FLOW_OK;
    }

    fs::path output_root(priv->output_directory);
    std::string label = cls_meta->label;
    std::replace(label.begin(), label.end(), ' ', '_');
    fs::path class_dir = output_root / label;
    
    fs::path dest_path;
    if (priv->preserve_path && !img_meta->rel_path.empty()) {
        dest_path = class_dir / img_meta->rel_path;
    } else {
        fs::path src_p(img_meta->file_path);
        dest_path = class_dir / src_p.filename();
    }

    // Create directories
    try {
        fs::create_directories(dest_path.parent_path());
    } catch (const fs::filesystem_error& e) {
        GST_ERROR_OBJECT(sink, "Failed to create directories: %s", e.what());
        return GST_FLOW_ERROR;
    }

    // Copy file
    try {
        // Use copy_options::overwrite_existing to act like 'cp'
        fs::copy_file(img_meta->file_path, dest_path, fs::copy_options::overwrite_existing);
        GST_INFO_OBJECT(sink, "Copied %s to %s (Class: %d)", 
                        img_meta->file_path.c_str(), dest_path.c_str(), cls_meta->class_id);
    } catch (const fs::filesystem_error& e) {
        GST_ERROR_OBJECT(sink, "Failed to copy file: %s", e.what());
        // Don't fail flow, just error log
    }

    return GST_FLOW_OK;
}

