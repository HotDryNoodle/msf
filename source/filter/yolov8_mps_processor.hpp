/* MSF YOLOv8 Processor - Object Detection Algorithm
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef __yolov8_mps_processor_HPP__
#define __yolov8_mps_processor_HPP__

#include "algorithm_processor.hpp"
#include "algorithm_element.hpp" // 包含基类定义
#include "algorithm_factory.hpp" // 包含宏定义
#include <opencv2/opencv.hpp>
#include <torch/script.h>
#include <string>
#include <vector>
#include <memory>
#include <cstdint>

namespace msf {

// Detection result structure
struct Detection {
    cv::Rect2f bbox;        // 边界框 (x, y, width, height)
    float confidence;       // 置信度
    int class_id;          // 类别ID
    std::string class_name; // 类别名称

    Detection() = default;
    Detection(const cv::Rect2f& bbox, float confidence, int class_id,
              const std::string& class_name = "")
        : bbox(bbox), confidence(confidence), class_id(class_id),
          class_name(class_name) {}
};

// YOLOv8 Object Detection Processor
class Yolov8Processor : public IAlgorithmProcessor {
public:
    Yolov8Processor();
    virtual ~Yolov8Processor() = default;
    
    // IAlgorithmProcessor interface implementation
    GstFlowReturn ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) override;
    bool SupportsInPlace() const override { return !draw_detections_; }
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
    // YOLOv8 algorithm parameters
    std::string model_path_;
    int input_size_;
    float conf_threshold_;
    float nms_threshold_;
    bool use_mps_;
    bool draw_detections_;
    
    // Statistics
    uint64_t detected_objects_;
    uint64_t processed_frames_;
    
    // Video info
    GstVideoInfo input_info_;
    GstVideoInfo output_info_;
    
    // YOLOv8 model components
    torch::jit::script::Module module_;
    at::Device device_;
    std::vector<std::string> class_names_;
    
    // Helper methods
    bool InitializeModel();
    cv::Mat ConvertGstFrameToMat(GstVideoFrame& frame);
    void ConvertMatToGstFrame(const cv::Mat& mat, GstVideoFrame& frame);
    at::Tensor PreprocessImage(const cv::Mat& image);
    std::vector<Detection> PostprocessOutput(const at::Tensor& output, 
                                            const cv::Size& original_size);
    void ApplyNms(std::vector<Detection>& detections);
    void DrawDetectionResults(cv::Mat& image, const std::vector<Detection>& detections);
    float CalculateIou(const cv::Rect2f& box1, const cv::Rect2f& box2);
    void ResetStatistics();
    std::vector<std::string> GetCocoClassNames();

};

} // namespace msf

#endif /* __yolov8_mps_processor_HPP__ */
