/* MSF Algorithm Element - C++ Implementation with C Interface
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef __algorithm_element_HPP__
#define __algorithm_element_HPP__

#include "algorithm_factory.hpp"
#include <memory>
#include <string>
#include <map>
#include <mutex>
#include <functional>
#include <gst/video/gstvideofilter.h>

G_BEGIN_DECLS

// Forward declarations for C interface
typedef struct _AlgorithmElement AlgorithmElement;
typedef struct _AlgorithmElementClass AlgorithmElementClass;

#define GST_TYPE_ALGORITHM_ELEMENT (algorithm_element_get_type())
G_DECLARE_DERIVABLE_TYPE(AlgorithmElement, algorithm_element, MSF, ALGORITHM_ELEMENT, GstVideoFilter)
// Property IDs

enum {
    ALGORITHM_ELEMENT_PROP_0,
    ALGORITHM_ELEMENT_PROP_ALGORITHM_TYPE,
    ALGORITHM_ELEMENT_PROP_ENABLED,
    ALGORITHM_ELEMENT_PROP_PASS_THROUGH,
    ALGORITHM_ELEMENT_PROP_ADD_METADATA,
    ALGORITHM_ELEMENT_PROP_LAST
};

// AlgorithmElement class structure (derivable)
struct _AlgorithmElementClass {
    GstVideoFilterClass parent_class;
    
    // Virtual methods for subclasses (optional)
    // void (*algorithm_changed)(AlgorithmElement *element, const gchar *algorithm_type);
};

// C interface functions
GType algorithm_element_get_type(void);

// Property setters/getters
void algorithm_element_set_property(GObject *object, guint prop_id,
                                   const GValue *value, GParamSpec *pspec);
void algorithm_element_get_property(GObject *object, guint prop_id,
                                   GValue *value, GParamSpec *pspec);

G_END_DECLS

// C++ interface for internal use
#ifdef __cplusplus
namespace msf {

// 前向申明
class IAlgorithmProcessor;
// C++ wrapper for AlgorithmElement
class AlgorithmElementImpl {
public:
    AlgorithmElementImpl();
    virtual ~AlgorithmElementImpl();
    
    // Processor management
    bool set_algorithm_type(const std::string& algorithm_type);
    const std::string& get_algorithm_type() const { return algorithm_type_; }
    
    // Processing methods
    GstFlowReturn transform_frame(GstVideoFrame* in_frame, GstVideoFrame* out_frame);
    bool set_info(GstVideoInfo* in_info, GstVideoInfo* out_info);
    
    // Lifecycle management
    bool start();
    bool stop();
    
    // Configuration
    void set_enabled(bool enabled) { enabled_ = enabled; }
    bool get_enabled() const { return enabled_; }
      
    void set_pass_through(bool pass_through) { pass_through_ = pass_through; }
    bool get_pass_through() const { return pass_through_; }
    
    void set_add_metadata(bool add_metadata) { add_metadata_ = add_metadata; }
    bool get_add_metadata() const { return add_metadata_; }
    
    // Statistics
    uint64_t get_processed_frames() const { return processed_frames_; }
    
    // Processor access (for property bridging)
    IAlgorithmProcessor* get_processor() { return processor_.get(); }
    const IAlgorithmProcessor* get_processor() const { return processor_.get(); }
    
    // Static property definitions cache for auto-registration
    template<typename ProcessorType>
    static PropertyDefinitions GetCachedPropertyDefinitions(const std::string& algorithm_type);

    // Internal implementation (non-template)
    static PropertyDefinitions GetCachedPropertyDefinitionsImpl(
        const std::string& algorithm_type, 
        std::function<PropertyDefinitions()> definition_creator);

    // Clear property cache (mainly for testing)
    static void ClearPropertyCache();

private:
    std::unique_ptr<IAlgorithmProcessor> processor_;
    std::string algorithm_type_;
    
    // Configuration parameters
    bool enabled_;
    bool pass_through_;
    bool add_metadata_;
    
    // Statistics
    uint64_t processed_frames_;
    GstClockTime processing_time_total_;
    GstClockTime processing_time_avg_;
    
    // Video info
    GstVideoInfo input_info_;
    GstVideoInfo output_info_;
    
    // Helper methods
    void reset_statistics();
    RsImageMeta create_metadata_from_frame(GstVideoFrame* frame);
    
    // Static property cache
    static std::map<std::string, PropertyDefinitions> property_definitions_cache_;
    static std::mutex cache_mutex_;
};

AlgorithmElementImpl* GetAlgorithmElementImpl(void* element);

// Template function to get processor from AlgorithmElement
template<typename ProcessorType>
ProcessorType* GetProcessorFromElement(void* element) {
    if (!element) return nullptr;
    auto* impl = GetAlgorithmElementImpl(element);
    if (!impl) return nullptr;
    auto* processor = impl->get_processor();
    return dynamic_cast<ProcessorType*>(processor);
}

// Template function implementation for cached property definitions (inline)
template<typename ProcessorType>
PropertyDefinitions AlgorithmElementImpl::GetCachedPropertyDefinitions(const std::string& algorithm_type) {
    return GetCachedPropertyDefinitionsImpl(algorithm_type, []() {
        std::unique_ptr<ProcessorType> temp_processor = std::make_unique<ProcessorType>();
        return temp_processor->GetPropertyDefinitions();
    });
}

} // namespace msf
#endif // __cplusplus

#endif /* __algorithm_element_HPP__ */
