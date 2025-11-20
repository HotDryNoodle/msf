/* MSF Image Filter Test Processor Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "image_filter_test_processor.hpp"
#include <gst/gst.h>
#include <glib.h>
#include <algorithm>
#include <cstring>

// 一行宏自动生成所有 GStreamer 样板代码和注册逻辑
DEFINE_GST_ALGORITHM_ELEMENT_WITH_PROPERTIES(msf::ImageFilterTestProcessor,
                            "ImageFilterTest",      // 算法类型名
                            ImageFilterTest,        // GStreamer元素类名
                            image_filter_test,      // 小写元素名
                            IMAGE_FILTER_TEST,      // 大写元素名
                            "Image Filter Test",    // 显示名称
                            "Filter/Video/Effect",  // 分类
                            "Applies binary threshold for testing algorithms", // 描述
                            "MSF Project");         // 作者

namespace msf {

#define THRESHOLD_VALUE_KEY    ("threshold-value")
#define INVERT_RESULT_KEY       ("invert-result")
#define THRESHOLD_TYPE_KEY      ("threshold-type")

ImageFilterTestProcessor::ImageFilterTestProcessor()
    : threshold_value_(128),
      invert_result_(false),
      threshold_type_(ThresholdType::BINARY),
      pixels_above_threshold_(0),
      pixels_below_threshold_(0),
      threshold_ratio_(0.0f),
      processed_frames_(0) {
    
    // Initialize video info structures
    gst_video_info_init(&input_info_);
    gst_video_info_init(&output_info_);
}

GstFlowReturn ImageFilterTestProcessor::ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) {
    // Get frame information
    GstVideoFormat format = GST_VIDEO_FRAME_FORMAT(&in_frame);
    int width = GST_VIDEO_FRAME_WIDTH(&in_frame);
    int height = GST_VIDEO_FRAME_HEIGHT(&in_frame);
    
    GST_DEBUG("Processing frame: %dx%d, format=%s, threshold=%u",
              width, height, gst_video_format_to_string(format), threshold_value_);
    
    // Copy input frame to output frame first
    gst_video_frame_copy(&out_frame, &in_frame);
    
    // Reset statistics for this frame
    ResetStatistics();
    
    // Process based on format (operate on out_frame)
    switch (format) {
        case GST_VIDEO_FORMAT_GRAY8:
            ApplyThresholdGray8(
                static_cast<uint8_t*>(GST_VIDEO_FRAME_PLANE_DATA(&out_frame, 0)),
                width, height,
                GST_VIDEO_FRAME_PLANE_STRIDE(&out_frame, 0)
            );
            break;
            
        case GST_VIDEO_FORMAT_GRAY16_LE:
            ApplyThresholdGray16(
                static_cast<uint16_t*>(GST_VIDEO_FRAME_PLANE_DATA(&out_frame, 0)),
                width, height,
                GST_VIDEO_FRAME_PLANE_STRIDE(&out_frame, 0) / 2
            );
            break;
            
        case GST_VIDEO_FORMAT_RGB:
        case GST_VIDEO_FORMAT_BGR:
            ApplyThresholdRgb(
                static_cast<uint8_t*>(GST_VIDEO_FRAME_PLANE_DATA(&out_frame, 0)),
                width, height,
                GST_VIDEO_FRAME_PLANE_STRIDE(&out_frame, 0)
            );
            break;
            
        default:
            GST_ERROR("Unsupported video format: %s",
                      gst_video_format_to_string(format));
            return GST_FLOW_ERROR;
    }
    
    // Calculate statistics
    CalculateThresholdRatio();
    processed_frames_++;
    
    GST_DEBUG("Threshold statistics: above=%llu, below=%llu, ratio=%.3f",
              static_cast<unsigned long long>(pixels_above_threshold_),
              static_cast<unsigned long long>(pixels_below_threshold_),
              threshold_ratio_);
    
    return GST_FLOW_OK;
}

GstFlowReturn ImageFilterTestProcessor::ProcessFrameIp(GstVideoFrame& frame) {
    // Get frame information
    GstVideoFormat format = GST_VIDEO_FRAME_FORMAT(&frame);
    int width = GST_VIDEO_FRAME_WIDTH(&frame);
    int height = GST_VIDEO_FRAME_HEIGHT(&frame);
    
    GST_DEBUG("Processing frame in-place: %dx%d, format=%s, threshold=%u",
              width, height, gst_video_format_to_string(format), threshold_value_);
    
    // Reset statistics for this frame
    ResetStatistics();
    
    // Process based on format (operate directly on frame)
    switch (format) {
        case GST_VIDEO_FORMAT_GRAY8:
            ApplyThresholdGray8(
                static_cast<uint8_t*>(GST_VIDEO_FRAME_PLANE_DATA(&frame, 0)),
                width, height,
                GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0)
            );
            break;
            
        case GST_VIDEO_FORMAT_GRAY16_LE:
            ApplyThresholdGray16(
                static_cast<uint16_t*>(GST_VIDEO_FRAME_PLANE_DATA(&frame, 0)),
                width, height,
                GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0) / 2
            );
            break;
            
        case GST_VIDEO_FORMAT_RGB:
        case GST_VIDEO_FORMAT_BGR:
            ApplyThresholdRgb(
                static_cast<uint8_t*>(GST_VIDEO_FRAME_PLANE_DATA(&frame, 0)),
                width, height,
                GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0)
            );
            break;
            
        default:
            GST_ERROR("Unsupported video format: %s",
                      gst_video_format_to_string(format));
            return GST_FLOW_ERROR;
    }
    
    // Calculate statistics
    CalculateThresholdRatio();
    processed_frames_++;
    
    GST_DEBUG("Threshold statistics: above=%llu, below=%llu, ratio=%.3f",
              static_cast<unsigned long long>(pixels_above_threshold_),
              static_cast<unsigned long long>(pixels_below_threshold_),
              threshold_ratio_);
    
    return GST_FLOW_OK;
}

bool ImageFilterTestProcessor::SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) {
    // Copy input/output info
    input_info_ = in_info;
    output_info_ = out_info;
    
    GST_DEBUG("Video info configured: %dx%d, format=%s",
              GST_VIDEO_INFO_WIDTH(&input_info_),
              GST_VIDEO_INFO_HEIGHT(&input_info_),
              gst_video_format_to_string(GST_VIDEO_INFO_FORMAT(&input_info_)));
    
    return true;
}

void ImageFilterTestProcessor::ApplyThresholdGray8(uint8_t* data, 
                                                    int width, int height, int stride) {
    uint8_t threshold = static_cast<uint8_t>(std::min(threshold_value_, 255u));
    
    for (int y = 0; y < height; y++) {
        uint8_t* row = data + y * stride;
        
        for (int x = 0; x < width; x++) {
            uint8_t pixel = row[x];
            uint8_t result = ApplyThresholdOperation(pixel, threshold);
            
            if (invert_result_) {
                result = 255 - result;
            }
            
            row[x] = result;
            
            // Update statistics
            if (pixel > threshold) {
                pixels_above_threshold_++;
            } else {
                pixels_below_threshold_++;
            }
        }
    }
}

void ImageFilterTestProcessor::ApplyThresholdGray16(uint16_t* data, 
                                                     int width, int height, int stride) {
    uint16_t threshold = static_cast<uint16_t>(std::min(threshold_value_, 65535u));
    
    for (int y = 0; y < height; y++) {
        uint16_t* row = data + y * stride;
        
        for (int x = 0; x < width; x++) {
            uint16_t pixel = row[x];
            uint16_t result = ApplyThresholdOperation(pixel, threshold);
            
            if (invert_result_) {
                result = 65535 - result;
            }
            
            row[x] = result;
            
            // Update statistics
            if (pixel > threshold) {
                pixels_above_threshold_++;
            } else {
                pixels_below_threshold_++;
            }
        }
    }
}

void ImageFilterTestProcessor::ApplyThresholdRgb(uint8_t* data, 
                                                  int width, int height, int stride) {
    uint8_t threshold = static_cast<uint8_t>(std::min(threshold_value_, 255u));
    
    for (int y = 0; y < height; y++) {
        uint8_t* row = data + y * stride;
        
        for (int x = 0; x < width; x++) {
            uint8_t r = row[x * 3 + 0];
            uint8_t g = row[x * 3 + 1];
            uint8_t b = row[x * 3 + 2];
            
            // Convert to grayscale using standard weights
            uint8_t gray = static_cast<uint8_t>(0.299f * r + 0.587f * g + 0.114f * b);
            uint8_t result = ApplyThresholdOperation(gray, threshold);
            
            if (invert_result_) {
                result = 255 - result;
            }
            
            // Set all three channels to the same value
            row[x * 3 + 0] = result;
            row[x * 3 + 1] = result;
            row[x * 3 + 2] = result;
            
            // Update statistics
            if (gray > threshold) {
                pixels_above_threshold_++;
            } else {
                pixels_below_threshold_++;
            }
        }
    }
}

void ImageFilterTestProcessor::ResetStatistics() {
    pixels_above_threshold_ = 0;
    pixels_below_threshold_ = 0;
    threshold_ratio_ = 0.0f;
    processed_frames_ = 0;
}

void ImageFilterTestProcessor::CalculateThresholdRatio() {
    uint64_t total_pixels = pixels_above_threshold_ + pixels_below_threshold_;
    if (total_pixels > 0) {
        threshold_ratio_ = static_cast<float>(pixels_above_threshold_) / total_pixels;
    } else {
        threshold_ratio_ = 0.0f;
    }
}

uint8_t ImageFilterTestProcessor::ApplyThresholdOperation(uint8_t pixel, uint8_t threshold) const {
    switch (threshold_type_) {
        case ThresholdType::BINARY:
            return (pixel > threshold) ? 255 : 0;
        case ThresholdType::BINARY_INV:
            return (pixel > threshold) ? 0 : 255;
        case ThresholdType::TRUNC:
            return (pixel > threshold) ? threshold : pixel;
        case ThresholdType::TOZERO:
            return (pixel > threshold) ? pixel : 0;
        case ThresholdType::TOZERO_INV:
            return (pixel > threshold) ? 0 : pixel;
        default:
            return (pixel > threshold) ? 255 : 0;
    }
}

uint16_t ImageFilterTestProcessor::ApplyThresholdOperation(uint16_t pixel, uint16_t threshold) const {
    switch (threshold_type_) {
        case ThresholdType::BINARY:
            return (pixel > threshold) ? 65535 : 0;
        case ThresholdType::BINARY_INV:
            return (pixel > threshold) ? 0 : 65535;
        case ThresholdType::TRUNC:
            return (pixel > threshold) ? threshold : pixel;
        case ThresholdType::TOZERO:
            return (pixel > threshold) ? pixel : 0;
        case ThresholdType::TOZERO_INV:
            return (pixel > threshold) ? 0 : pixel;
        default:
            return (pixel > threshold) ? 65535 : 0;
    }
}

//==============================================================================
// Property Management Interface Implementation
//==============================================================================

PropertyDefinitions ImageFilterTestProcessor::GetPropertyDefinitions() const {
    PropertyDefinitions definitions;
    
    // Threshold value property
    PropertyDefinition threshold_value_def(THRESHOLD_VALUE_KEY, PROPERTY_TYPE_INTEGER, 
                                          PropertyValue(128),
                                          "Threshold value for image processing (0-255)");
    threshold_value_def.min_value = Optional<PropertyValue>(PropertyValue(0));
    threshold_value_def.max_value = Optional<PropertyValue>(PropertyValue(255));
    definitions.emplace_back(threshold_value_def);
    
    // Invert result property
    PropertyDefinition invert_result_def(INVERT_RESULT_KEY, PROPERTY_TYPE_BOOLEAN, 
                                        PropertyValue(false),
                                        "Invert the threshold result");
    definitions.emplace_back(invert_result_def);
    
    // Threshold type property
    PropertyDefinition threshold_type_def(THRESHOLD_TYPE_KEY, PROPERTY_TYPE_INTEGER, 
                                         PropertyValue(0),
                                         "Threshold type (0=BINARY, 1=BINARY_INV, 2=TRUNC, 3=TOZERO, 4=TOZERO_INV)");
    threshold_type_def.min_value = Optional<PropertyValue>(PropertyValue(0));
    threshold_type_def.max_value = Optional<PropertyValue>(PropertyValue(4));
    definitions.emplace_back(threshold_type_def);
    
    // test string
    PropertyDefinition test_string("test-string", PROPERTY_TYPE_STRING, 
                                    PropertyValue("asdadgbktrgtregk"), "test-string");
    definitions.emplace_back(test_string);   

    return definitions;
}

bool ImageFilterTestProcessor::SetProperty(const std::string& name, const PropertyValue& value) {
    auto defines = GetPropertyDefinitions();
    auto it = std::find_if(defines.begin(), defines.end(), [&name](PropertyDefinition& m){
        if( m.name == name )  return true;
        return false;
    });
    if(it != defines.end() && it->ValidateValue(value)){
        if (name == THRESHOLD_VALUE_KEY) {
            threshold_value_ = static_cast<uint32_t>(value.Get<int>());
        } else if (name == INVERT_RESULT_KEY) {
            invert_result_ = value.Get<bool>();
        } else if (name == THRESHOLD_TYPE_KEY) {
            threshold_type_ = static_cast<ThresholdType>(value.Get<int>());
        } else {
            return false;
        }
        return true;
    }
    else{
        GST_WARNING("SetProperty err: can't find name or value is invaild!");
        return false;
    }
}

PropertyValue ImageFilterTestProcessor::GetProperty(const std::string& name) const {
    if (name == THRESHOLD_VALUE_KEY) {
        return PropertyValue(static_cast<int>(threshold_value_));
    } else if (name == INVERT_RESULT_KEY) {
        return PropertyValue(invert_result_);
    } else if (name == THRESHOLD_TYPE_KEY) {
        return PropertyValue(static_cast<int>(threshold_type_));
    }
    
    // Return default string value for unknown properties
    return PropertyValue(std::string(""));
}

} // namespace msf
