/*==========================================================
Copyright (c) 2025 Bejng KJZT::ZNZX Co.,Ltd.
Unpublished - All rights reserved

===========================================================
File description:
    该类用于封装【视觉检测算法】：由输入图像，计算出目标的图像的类别码，并返回结果

===========================================================
Date            Name                 Description of Change
17-11-2025      HotDryNoodelGG            Written
==========================================================*/

#pragma once

#include <stdint.h>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "algorithm_element.hpp" // 包含基类定义
#include "algorithm_factory.hpp" // 包含宏定义

// #include "detect.h"
#include "lynsdk.hpp"

// const size_t IMAGE_PIXEL_W = 640;
// const size_t IMAGE_PIXEL_H = 640;

namespace lyn_param {

// enum class EChannelType { gray = 0, rgb, bgr, undefined};

// EChannelType get_channeltype(const std::string&);

// enum class EYoloType { yolov5 = 0, yolov8, yolov9, undefined};

// typedef struct YoloParam {
//     float    score_threshold = 0.25f;
//     float    nms_threshold   = 0.45f;
//     int      nms_top_k       = 500u;
//     EChannelType type        = EChannelType::bgr;
//     EYoloType yolo_type      = EYoloType::yolov5;
// } YoloParam;

}  // namespace lyn_param

namespace msf {
// preprocess types
enum class PreProcessType : int32_t {
    PADDING = 0,
    RESIZE,
    PADDING_RESIZE
};

using namespace lynsdk::utils;
class ClassifierProcessor : public IAlgorithmProcessor {
  public:
    ClassifierProcessor();
    virtual ~ClassifierProcessor() { Close(); };

    // IAlgorithmProcessor interface implementation
    GstFlowReturn ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) override;
    void UpdateMeta(RsImageMeta& meta) override;
    // bool ConfigureAlgorithm(GHashTable* params) override;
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
    int input_size_;              // Detection model input size
    PreProcessType pre_process_type_ = PreProcessType::PADDING;
    lynsdk::Model* model_ = nullptr;

    // Video info
    GstVideoInfo input_info_;
    GstVideoInfo output_info_;

    // Lynxi hardware acceleration components
    uint32_t device_id_;                // Lynxi device ID
    lynsdk::Stream* send_stream_;       // Detection model send stream
    lynsdk::Stream* recv_stream_;       // Detection model receive stream

    // Core algorithm methods (three-stage processing)
    bool InitializeModels();
    uint8_t RunPrediction(cv::Mat& image);
    // Helper methods - Detection (YOLOv8)
    void PreprocessForDetection(const cv::Mat& image, lynsdk::LynData& input_data);

    // Helper methods - files classification
    void ImageFileClassification(std::string image_file_path, const uint8_t class_id);
};

}

#endif
