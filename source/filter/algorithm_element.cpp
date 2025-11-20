/* MSF Algorithm Element Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "algorithm_element.hpp"
#include "../public/msf_meta_base.h"
#include <gst/gst.h>
#include <gst/video/video.h>
#include <string.h>

// Pad templates
static GstStaticPadTemplate sink_template = GST_STATIC_PAD_TEMPLATE(
    "sink",
    GST_PAD_SINK,
    GST_PAD_ALWAYS,
    GST_STATIC_CAPS(
        "video/x-raw, "
        "format=(string)GRAY8, "
        "width=(int)[1,2147483647], "
        "height=(int)[1,2147483647], "
        "framerate=(fraction)[0/1,2147483647/1]; "
        
        "video/x-raw, "
        "format=(string)GRAY16_LE, "
        "width=(int)[1,2147483647], "
        "height=(int)[1,2147483647], "
        "framerate=(fraction)[0/1,2147483647/1]; "
        
        "video/x-raw, "
        "format=(string)RGB, "
        "width=(int)[1,2147483647], "
        "height=(int)[1,2147483647], "
        "framerate=(fraction)[0/1,2147483647/1]; "
        
        "video/x-raw, "
        "format=(string)BGR, "
        "width=(int)[1,2147483647], "
        "height=(int)[1,2147483647], "
        "framerate=(fraction)[0/1,2147483647/1]"
    )
);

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
        
        "video/x-raw, "
        "format=(string)GRAY16_LE, "
        "width=(int)[1,2147483647], "
        "height=(int)[1,2147483647], "
        "framerate=(fraction)[0/1,2147483647/1]; "
        
        "video/x-raw, "
        "format=(string)RGB, "
        "width=(int)[1,2147483647], "
        "height=(int)[1,2147483647], "
        "framerate=(fraction)[0/1,2147483647/1]; "
        
        "video/x-raw, "
        "format=(string)BGR, "
        "width=(int)[1,2147483647], "
        "height=(int)[1,2147483647], "
        "framerate=(fraction)[0/1,2147483647/1]"
    )
);

// Private data structure for AlgorithmElement
typedef struct _AlgorithmElementPrivate AlgorithmElementPrivate;
struct _AlgorithmElementPrivate {
    msf::AlgorithmElementImpl* impl;
};

// Debug category
GST_DEBUG_CATEGORY_STATIC(algorithm_element_debug);
#define GST_CAT_DEFAULT algorithm_element_debug

// Property specifications
static GParamSpec *algorithm_properties[ALGORITHM_ELEMENT_PROP_LAST] = { NULL, };

// Function prototypes
static void algorithm_element_finalize(GObject *object);
static void algorithm_element_class_init(AlgorithmElementClass *klass);
static void algorithm_element_init(AlgorithmElement *element);

// GstVideoFilter methods
static GstFlowReturn algorithm_element_transform_frame(GstVideoFilter *filter,
                                                      GstVideoFrame *in_frame,
                                                      GstVideoFrame *out_frame);
static GstFlowReturn algorithm_element_transform_frame_ip(GstVideoFilter *filter,
                                                         GstVideoFrame *frame);
static gboolean algorithm_element_set_info(GstVideoFilter *filter,
                                          GstCaps *incaps, GstVideoInfo *in_info,
                                          GstCaps *outcaps, GstVideoInfo *out_info);

// GstBaseTransform methods
static gboolean algorithm_element_start(GstBaseTransform *trans);
static gboolean algorithm_element_stop(GstBaseTransform *trans);

G_DEFINE_ABSTRACT_TYPE_WITH_CODE(AlgorithmElement, algorithm_element, GST_TYPE_VIDEO_FILTER,
    G_ADD_PRIVATE(AlgorithmElement)
    GST_DEBUG_CATEGORY_INIT(algorithm_element_debug, "algorithmelement", 0, 
                           "Algorithm Element Base Class"));

static void algorithm_element_class_init(AlgorithmElementClass *klass) {
    GObjectClass *gobject_class = G_OBJECT_CLASS(klass);
    GstElementClass *element_class = GST_ELEMENT_CLASS(klass);
    GstBaseTransformClass *basetrans_class = GST_BASE_TRANSFORM_CLASS(klass);
    GstVideoFilterClass *videofilter_class = GST_VIDEO_FILTER_CLASS(klass);
    
    gobject_class->finalize = algorithm_element_finalize;
    gobject_class->set_property = algorithm_element_set_property;
    gobject_class->get_property = algorithm_element_get_property;
    
    // Install properties
    algorithm_properties[ALGORITHM_ELEMENT_PROP_ALGORITHM_TYPE] =
        g_param_spec_string("algorithm-type", "Algorithm Type",
                           "Type of algorithm processor to use",
                           "",
                           static_cast<GParamFlags>(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));
                           
    algorithm_properties[ALGORITHM_ELEMENT_PROP_ENABLED] =
        g_param_spec_boolean("enabled", "Enabled",
                           "Enable algorithm processing",
                           TRUE,
                           static_cast<GParamFlags>(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));
                          
    algorithm_properties[ALGORITHM_ELEMENT_PROP_PASS_THROUGH] =
        g_param_spec_boolean("pass-through", "Pass Through",
                           "Pass frames through without processing",
                           FALSE,
                           static_cast<GParamFlags>(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));
    
    g_object_class_install_properties(gobject_class, ALGORITHM_ELEMENT_PROP_LAST, 
                                     algorithm_properties);
    
    // Set element metadata
    gst_element_class_set_static_metadata(element_class,
                                         "Algorithm Element Base",
                                         "Filter/Video",
                                         "Abstract base class for video processing algorithms",
                                         "MSF Project");
    gst_element_class_add_static_pad_template(element_class, &sink_template);
    gst_element_class_add_static_pad_template(element_class, &src_template);

    // Set method implementations
    basetrans_class->start = GST_DEBUG_FUNCPTR(algorithm_element_start);
    basetrans_class->stop = GST_DEBUG_FUNCPTR(algorithm_element_stop);
    videofilter_class->transform_frame = GST_DEBUG_FUNCPTR(algorithm_element_transform_frame);
    videofilter_class->transform_frame_ip = GST_DEBUG_FUNCPTR(algorithm_element_transform_frame_ip);
    videofilter_class->set_info = GST_DEBUG_FUNCPTR(algorithm_element_set_info);
}

static void algorithm_element_init(AlgorithmElement *element) {
    AlgorithmElementPrivate *priv = 
        static_cast<AlgorithmElementPrivate*>(algorithm_element_get_instance_private(element));
    
    try {
        priv->impl = new msf::AlgorithmElementImpl();
    } catch (const std::exception& e) {
        GST_ERROR_OBJECT(element, "Failed to create AlgorithmElementImpl: %s", e.what());
        priv->impl = nullptr;
    }
}

static void algorithm_element_finalize(GObject *object) {
    AlgorithmElement *element = MSF_ALGORITHM_ELEMENT(object);
    AlgorithmElementPrivate *priv = 
        static_cast<AlgorithmElementPrivate*>(algorithm_element_get_instance_private(element));
    
    if (priv->impl) {
        delete priv->impl;
        priv->impl = nullptr;
    }
    
    G_OBJECT_CLASS(algorithm_element_parent_class)->finalize(object);
}

static gboolean algorithm_element_start(GstBaseTransform *trans) {
    AlgorithmElement *element = MSF_ALGORITHM_ELEMENT(trans);
    AlgorithmElementPrivate *priv = 
        static_cast<AlgorithmElementPrivate*>(algorithm_element_get_instance_private(element));
    
    if (!priv->impl) {
        GST_ERROR_OBJECT(element, "No implementation instance");
        return FALSE;
    }
    
    if (!priv->impl->start()) {
        GST_ERROR_OBJECT(element, "Failed to start processor");
        return FALSE;
    }
    
    GST_INFO_OBJECT(element, "Algorithm element started");
    return TRUE;
}

static gboolean algorithm_element_stop(GstBaseTransform *trans) {
    AlgorithmElement *element = MSF_ALGORITHM_ELEMENT(trans);
    AlgorithmElementPrivate *priv = 
        static_cast<AlgorithmElementPrivate*>(algorithm_element_get_instance_private(element));
    
    if (!priv->impl) {
        GST_ERROR_OBJECT(element, "No implementation instance");
        return FALSE;
    }
    
    if (!priv->impl->stop()) {
        GST_ERROR_OBJECT(element, "Failed to stop processor");
        return FALSE;
    }
    
    GST_INFO_OBJECT(element, "Algorithm element stopped");
    return TRUE;
}

static GstFlowReturn algorithm_element_transform_frame(GstVideoFilter *filter,
                                                      GstVideoFrame *in_frame,
                                                      GstVideoFrame *out_frame) {
    AlgorithmElement *element = MSF_ALGORITHM_ELEMENT(filter);
    AlgorithmElementPrivate *priv = 
        static_cast<AlgorithmElementPrivate*>(algorithm_element_get_instance_private(element));
    
    if (!priv->impl) {
        GST_ERROR_OBJECT(element, "No implementation instance");
        return GST_FLOW_ERROR;
    }
    
    return priv->impl->transform_frame(in_frame, out_frame);
}

static GstFlowReturn algorithm_element_transform_frame_ip(GstVideoFilter *filter,
                                                         GstVideoFrame *frame) {
    AlgorithmElement *element = MSF_ALGORITHM_ELEMENT(filter);
    AlgorithmElementPrivate *priv = 
        static_cast<AlgorithmElementPrivate*>(algorithm_element_get_instance_private(element));
    
    if (!priv->impl) {
        GST_ERROR_OBJECT(element, "No implementation instance");
        return GST_FLOW_ERROR;
    }
    
    return priv->impl->transform_frame_ip(frame);
}

static gboolean algorithm_element_set_info(GstVideoFilter *filter,
                                          GstCaps * /* incaps */, GstVideoInfo *in_info,
                                          GstCaps * /* outcaps */, GstVideoInfo *out_info) {
    AlgorithmElement *element = MSF_ALGORITHM_ELEMENT(filter);
    AlgorithmElementPrivate *priv = 
        static_cast<AlgorithmElementPrivate*>(algorithm_element_get_instance_private(element));
    
    if (!priv->impl) {
        GST_ERROR_OBJECT(element, "No implementation instance");
        return FALSE;
    }

    // 根据 processor 的能力设置 in-place 支持
    if (priv->impl->get_processor()) {
        bool supports_in_place = priv->impl->get_processor()->SupportsInPlace();
        gst_base_transform_set_in_place(GST_BASE_TRANSFORM(element), supports_in_place);
        GST_DEBUG_OBJECT(element, "Set in-place capability: %s", 
                        supports_in_place ? "yes" : "no");
    }

    return priv->impl->set_info(in_info, out_info) ? TRUE : FALSE;
}

// Property interface implementation
void algorithm_element_set_property(GObject *object, guint prop_id,
                                   const GValue *value, GParamSpec *pspec) {
    AlgorithmElement *element = MSF_ALGORITHM_ELEMENT(object);
    AlgorithmElementPrivate *priv = 
        static_cast<AlgorithmElementPrivate*>(algorithm_element_get_instance_private(element));
    
    if (!priv->impl) {
        GST_ERROR_OBJECT(element, "No implementation instance");
        return;
    }
    
    switch (prop_id) {
        case ALGORITHM_ELEMENT_PROP_ALGORITHM_TYPE: {
            const gchar* type_str = g_value_get_string(value);
            if (type_str) {
                priv->impl->set_algorithm_type(std::string(type_str));
            }
            break;
        }
        case ALGORITHM_ELEMENT_PROP_ENABLED:
            priv->impl->set_enabled(g_value_get_boolean(value));
            break;
        case ALGORITHM_ELEMENT_PROP_PASS_THROUGH:
            priv->impl->set_pass_through(g_value_get_boolean(value));
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

void algorithm_element_get_property(GObject *object, guint prop_id,
                                   GValue *value, GParamSpec *pspec) {
    AlgorithmElement *element = MSF_ALGORITHM_ELEMENT(object);
    AlgorithmElementPrivate *priv = 
        static_cast<AlgorithmElementPrivate*>(algorithm_element_get_instance_private(element));
    
    if (!priv->impl) {
        GST_ERROR_OBJECT(element, "No implementation instance");
        return;
    }
    
    switch (prop_id) {
        case ALGORITHM_ELEMENT_PROP_ALGORITHM_TYPE:
            g_value_set_string(value, priv->impl->get_algorithm_type().c_str());
            break;
        case ALGORITHM_ELEMENT_PROP_ENABLED:
            g_value_set_boolean(value, priv->impl->get_enabled());
            break;
        case ALGORITHM_ELEMENT_PROP_PASS_THROUGH:
            g_value_set_boolean(value, priv->impl->get_pass_through());
            break;
        default:
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
            break;
    }
}

// C++ Implementation
namespace msf {

// Static member definitions
std::map<std::string, PropertyDefinitions> AlgorithmElementImpl::property_definitions_cache_;
std::mutex AlgorithmElementImpl::cache_mutex_;

AlgorithmElementImpl::AlgorithmElementImpl()
    : enabled_(true),
      pass_through_(false),
      supports_in_place_(false) {
    gst_video_info_init(&input_info_);
    gst_video_info_init(&output_info_);
}

AlgorithmElementImpl::~AlgorithmElementImpl() = default;

bool AlgorithmElementImpl::set_algorithm_type(const std::string& algorithm_type) {
    if (algorithm_type == algorithm_type_) {
        return true; // No change needed
    }
    
    // Create new processor
    auto new_processor = AlgorithmFactory::GetInstance().CreateProcessor(algorithm_type);
    if (!new_processor) {
        GST_ERROR("Failed to create processor for type: %s", algorithm_type.c_str());
        return false;
    }
    
    // Replace existing processor
    processor_ = std::move(new_processor);
    algorithm_type_ = algorithm_type;
    
    // Check if processor supports in-place processing
    supports_in_place_ = processor_->SupportsInPlace();
    
    // Configure the new processor
    
    GST_INFO("Algorithm type changed to: %s (in-place: %s)", 
             algorithm_type_.c_str(), 
             supports_in_place_ ? "yes" : "no");
    return true;
}

GstFlowReturn AlgorithmElementImpl::transform_frame(GstVideoFrame* in_frame, 
                                                   GstVideoFrame* out_frame) {
    if (!processor_) {
        // No processor available, just copy frame
        gst_video_frame_copy(out_frame, in_frame);
        return GST_FLOW_OK;
    }
    
    if (!enabled_ || pass_through_) {
        // Pass-through mode
        gst_video_frame_copy(out_frame, in_frame);
        return GST_FLOW_OK;
    }
    
    // Process frame with dual-frame interface (processor handles data transfer)
    GstFlowReturn result = processor_->ProcessFrame(*in_frame, *out_frame);
    
    // Copy all meta from input buffer to output buffer
    // This ensures upstream meta (e.g., ImageDirMeta) are automatically
    // transferred via their transform functions, as designed by the meta system.
    // Processor only needs to add its own meta (e.g., ClassificationMeta).
    if (result == GST_FLOW_OK && in_frame->buffer != out_frame->buffer) {
        GstMeta* meta = NULL;
        GstBuffer* src_buf = in_frame->buffer;
        GstBuffer* dst_buf = out_frame->buffer;
        gpointer state = NULL;
        
        // Iterate through all meta in source buffer and copy them to destination buffer
        // This will automatically call each meta's transform function
        while ((meta = gst_buffer_iterate_meta(src_buf, &state))) {
            const GstMetaInfo* meta_info = meta->info;
            if (meta_info->transform_func) {
                // Call the transform function to copy meta to destination buffer
                meta_info->transform_func(dst_buf, meta, src_buf, 0, NULL);
            }
        }
    }
    return result;
}

GstFlowReturn AlgorithmElementImpl::transform_frame_ip(GstVideoFrame* frame) {
    if (!processor_) {
        // No processor available, signal to fall back to transform_frame
        return GST_BASE_TRANSFORM_FLOW_DROPPED;
    }
    
    if (!enabled_ || pass_through_) {
        // Pass-through mode, no processing needed
        return GST_FLOW_OK;
    }
    
    if (!supports_in_place_) {
        // Processor doesn't support in-place, signal to fall back to transform_frame
        return GST_BASE_TRANSFORM_FLOW_DROPPED;
    }
    
    // Process frame in-place
    GstFlowReturn result = processor_->ProcessFrameIp(*frame);
    
    // In in-place mode, buffer is the same, so meta already exists
    // Processor only needs to add its own meta (e.g., ClassificationMeta)
    // No need to copy meta as they're already in the same buffer
    
    return result;
}

bool AlgorithmElementImpl::set_info(GstVideoInfo* in_info, GstVideoInfo* out_info) {
    input_info_ = *in_info;
    output_info_ = *out_info;
    
    if (processor_) {
        return processor_->SetInfo(input_info_, output_info_);
    }
    
    return true;
}

bool AlgorithmElementImpl::start() {
    if (processor_) {
        return processor_->Start();
    }
    return true;
}

bool AlgorithmElementImpl::stop() {
    if (processor_) {
        return processor_->Stop();
    }
    return true;
}

AlgorithmElementImpl* GetAlgorithmElementImpl(void* element){
    if (!element) return nullptr;
    auto* impl = static_cast<AlgorithmElementPrivate*>(
        algorithm_element_get_instance_private(static_cast<AlgorithmElement*>(element)))->impl;
    if (!impl) return nullptr;
    return impl;
}

// Non-template implementation for cached property definitions
PropertyDefinitions AlgorithmElementImpl::GetCachedPropertyDefinitionsImpl(
    const std::string& algorithm_type, 
    std::function<PropertyDefinitions()> definition_creator) {
    std::lock_guard<std::mutex> lock(cache_mutex_);
    
    // Check if definitions are already cached
    auto it = property_definitions_cache_.find(algorithm_type);
    if (it != property_definitions_cache_.end()) {
        GST_DEBUG("Using cached property definitions for %s", algorithm_type.c_str());
        return it->second;
    }
    
    // Create property definitions using the provided creator function
    try {
        GST_INFO("Creating property definitions cache for %s", algorithm_type.c_str());
        PropertyDefinitions definitions = definition_creator();
        
        // Cache the definitions
        property_definitions_cache_[algorithm_type] = definitions;
        GST_INFO("Cached %zu property definitions for %s", definitions.size(), algorithm_type.c_str());
        
        return definitions;
    } catch (const std::exception& e) {
        GST_ERROR("Failed to create property definitions for %s: %s", algorithm_type.c_str(), e.what());
        // Return empty definitions as fallback
        return PropertyDefinitions();
    }
}

void AlgorithmElementImpl::ClearPropertyCache() {
    std::lock_guard<std::mutex> lock(cache_mutex_);
    property_definitions_cache_.clear();
    GST_DEBUG("Property definitions cache cleared");
}

} // namespace msf
