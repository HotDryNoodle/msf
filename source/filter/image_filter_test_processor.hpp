/* MSF Image Filter Test Processor - Binary Threshold Algorithm
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef __IMAGE_FILTER_TEST_PROCESSOR_HPP__
#define __IMAGE_FILTER_TEST_PROCESSOR_HPP__

#include "algorithm_processor.hpp"
#include "algorithm_element.hpp" // 包含基类定义
#include "algorithm_factory.hpp" // 包含宏定义
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <cstdint>

namespace msf {

// Threshold types
enum class ThresholdType : int32_t {
    BINARY = 0,       /* dst = (src > thresh) ? 255 : 0 */
    BINARY_INV = 1,   /* dst = (src > thresh) ? 0 : 255 */
    TRUNC = 2,        /* dst = (src > thresh) ? thresh : src */
    TOZERO = 3,       /* dst = (src > thresh) ? src : 0 */
    TOZERO_INV = 4    /* dst = (src > thresh) ? 0 : src */
};

// Image Filter Test Processor implementing binary threshold algorithm
class ImageFilterTestProcessor : public IAlgorithmProcessor {
public:
    ImageFilterTestProcessor();
    virtual ~ImageFilterTestProcessor() = default;
    
    // IAlgorithmProcessor interface implementation
    GstFlowReturn ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) override;
    bool SupportsInPlace() const override { return true; }
    GstFlowReturn ProcessFrameIp(GstVideoFrame& frame) override;
    bool SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) override;
    
    // Property management methods (New property system)
    PropertyDefinitions GetPropertyDefinitions() const override;
    bool SetProperty(const std::string& name, const PropertyValue& value) override;
    PropertyValue GetProperty(const std::string& name) const override;

protected:
    // Video info accessors
    const GstVideoInfo& GetInputInfo() const { return input_info_; }
    const GstVideoInfo& GetOutputInfo() const { return output_info_; }

private:
    // Algorithm parameters
    uint32_t threshold_value_;
    bool invert_result_;
    ThresholdType threshold_type_;
    
    // Statistics
    uint64_t pixels_above_threshold_;
    uint64_t pixels_below_threshold_;
    float threshold_ratio_;
    
    // Video info
    GstVideoInfo input_info_;
    GstVideoInfo output_info_;
    
    // State
    uint64_t processed_frames_;
    
    // Processing methods for different formats
    void ApplyThresholdGray8(uint8_t* data, int width, int height, int stride);
    void ApplyThresholdGray16(uint16_t* data, int width, int height, int stride);
    void ApplyThresholdRgb(uint8_t* data, int width, int height, int stride);
    
    // Helper methods
    void ResetStatistics();
    void CalculateThresholdRatio();
    uint8_t ApplyThresholdOperation(uint8_t pixel, uint8_t threshold) const;
    uint16_t ApplyThresholdOperation(uint16_t pixel, uint16_t threshold) const;

};

} // namespace msf

#endif /* __IMAGE_FILTER_TEST_PROCESSOR_HPP__ */
