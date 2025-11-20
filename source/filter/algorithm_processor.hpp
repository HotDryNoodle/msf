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

// Abstract Algorithm Processor Interface
class IAlgorithmProcessor {
public:
    virtual ~IAlgorithmProcessor() = default;
    
    // Core processing method
    virtual GstFlowReturn ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) = 0;
    
    // In-place processing support (optional, for performance optimization)
    // Returns true if this processor supports in-place processing
    virtual bool SupportsInPlace() const { return false; }
    
    // In-place processing method (optional)
    // Only called if SupportsInPlace() returns true
    // Default implementation returns GST_FLOW_NOT_SUPPORTED to fall back to ProcessFrame
    virtual GstFlowReturn ProcessFrameIp(GstVideoFrame& frame) {
        (void)frame;  // Unused parameter
        return GST_FLOW_NOT_SUPPORTED;
    }
    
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

