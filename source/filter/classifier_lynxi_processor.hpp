/*==========================================================
Copyright (c) 2025 Bejng KJZT::ZNZX Co.,Ltd.
Unpublished - All rights reserved

===========================================================
File description:
    该类用于封装【视觉分类算法】：由输入图像，计算出目标的图像的类别码，并返回结果

===========================================================
Date            Name                 Description of Change
17-11-2025      HotDryNoodelGG            Written
==========================================================*/

#ifndef __CLASSIFIER_LYNXI_PROCESSOR_HPP__
#define __CLASSIFIER_LYNXI_PROCESSOR_HPP__

#include <stdint.h>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <opencv2/opencv.hpp>
#include <gst/gst.h>
#include <gst/video/video.h>
#include "algorithm_element.hpp" // 包含基类定义
#include "algorithm_factory.hpp" // 包含宏定义

#include "lynsdk.hpp"
#include "environment.h"
#include "func.h"

namespace msf {
// preprocess types
enum class PreProcessType : int32_t {
    PADDING = 0,
    RESIZE,
    PADDING_RESIZE
};

using namespace lynsdk::utils;

class ClassifierLynxiProcessor : public IAlgorithmProcessor {
  public:
    ClassifierLynxiProcessor();
    virtual ~ClassifierLynxiProcessor() { Close(); };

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
    std::string model_path_;      // classifier model path
    std::string labels_file_;     // labels file path
    int input_size_;              // Classification model input size
    PreProcessType pre_process_type_ = PreProcessType::RESIZE;

    bool model_loaded_ = false;   // Model loading status flag

    // Lynxi hardware acceleration components
    uint32_t device_id_;                // Lynxi device ID
    lynsdk::Stream* send_stream_ = nullptr;       // Classification model send stream
    lynsdk::Stream* recv_stream_ = nullptr;       // Classification model receive stream
    lynsdk::Model* model_ = nullptr;
    // Labels
    std::vector<std::string> labels_;

    // Video info
    GstVideoInfo input_info_;
    GstVideoInfo output_info_;

    // Core algorithm methods
    bool InitializeModels();
    void Close();
    
    // Helper methods - Preprocessing
    void PreprocessForClassification(const cv::Mat& image, lynsdk::LynData& input_data);
    
    // Helper methods - Postprocessing
    struct ClassificationResult {
        int class_id;
        std::string label;
        float confidence;
    };
    ClassificationResult PostprocessForClassification(lynsdk::LynData& output_data);
    
    // Helper methods - Labels
    void LoadLabels();
    
    // Helper methods - files classification
    void ImageFileClassification(std::string image_file_path, const uint8_t class_id);
};

}

#endif // __CLASSIFIER_LYNXI_PROCESSOR_HPP__
