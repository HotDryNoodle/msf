/* MSF Algorithm Processor Interface
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef __ALGORITHM_PROCESSOR_HPP__
#define __ALGORITHM_PROCESSOR_HPP__

#include <memory>
#include <string>
#include <array>
#include <gst/gst.h>
#include <gst/video/video.h>
#include "../public/property_system.hpp"

// Forward declarations
extern "C" {
    typedef struct _GHashTable GHashTable;
    typedef struct _GstVideoFrame GstVideoFrame;
    typedef struct _GstVideoInfo GstVideoInfo;
    typedef guint64 GstClockTime;
}

namespace msf {

// RS Image Metadata structure
class RsImageMeta {
public:
    std::array<double, 6> geo_transform{};
    std::string projection;
    std::string coordinate_system;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t band_count = 0;
    uint32_t pixel_depth = 0;
    GstVideoFormat format = GST_VIDEO_FORMAT_UNKNOWN;
    std::string sensor_name;
    std::string satellite_name;
    GstClockTime acquisition_time = 0;
    
    RsImageMeta() = default;
    virtual ~RsImageMeta() = default;
    
    // Copy constructor and assignment
    RsImageMeta(const RsImageMeta&) = default;
    RsImageMeta& operator=(const RsImageMeta&) = default;
    
    // Move constructor and assignment
    RsImageMeta(RsImageMeta&&) = default;
    RsImageMeta& operator=(RsImageMeta&&) = default;
};

// Abstract Algorithm Processor Interface
class IAlgorithmProcessor {
public:
    virtual ~IAlgorithmProcessor() = default;
    
    // Core processing method
    virtual GstFlowReturn ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) = 0;
    
    // Metadata update method
    virtual void UpdateMeta(RsImageMeta& meta) = 0;
    
    // Video info configuration method
    virtual bool SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) = 0;
    
    // Lifecycle management methods (with default implementation)
    virtual bool Start() { return true; }
    virtual bool Stop() { return true; }
    
    // Property management methods (New property system)
    virtual PropertyDefinitions GetPropertyDefinitions() const = 0;
    virtual bool SetProperty(const std::string& name, const PropertyValue& value) = 0;
    virtual PropertyValue GetProperty(const std::string& name) const = 0;

protected:
    // Protected constructor to prevent direct instantiation
    IAlgorithmProcessor() = default;
    
    // Non-copyable
    IAlgorithmProcessor(const IAlgorithmProcessor&) = delete;
    IAlgorithmProcessor& operator=(const IAlgorithmProcessor&) = delete;
    
    // Non-movable  
    IAlgorithmProcessor(IAlgorithmProcessor&&) = delete;
    IAlgorithmProcessor& operator=(IAlgorithmProcessor&&) = delete;
};

} // namespace msf

#endif /* __ALGORITHM_PROCESSOR_HPP__ */

