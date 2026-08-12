/*==========================================================
Copyright (c) 2023 Bejng KJZT::ZNZX Co.,Ltd.
Unpublished - All rights reserved

===========================================================
File description:
    该类用于封装【视觉检测算法】：由输入图像，计算出目标的图像位置
    【bounding box】以及【类型】【置信度】等相关信息

===========================================================
Date            Name                 Description of Change
21-7-2023       HotDryNoodelGG            Written
==========================================================*/

#ifndef __YOLOV5_INFER_H
#define __YOLOV5_INFER_H

#include <stdint.h>
#include <atomic>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "algorithm_element.hpp" // 包含基类定义
#include "algorithm_factory.hpp" // 包含宏定义

#include "detect.h"
#include "lynsdk.hpp"

// const size_t IMAGE_PIXEL_W = 640;
// const size_t IMAGE_PIXEL_H = 640;

namespace lyn_param {

enum class EChannelType { gray = 0, rgb, bgr, undefined};

EChannelType get_channeltype(const std::string&);

enum class EYoloType { yolov5 = 0, yolov8, yolov9, undefined};

typedef struct YoloParam {
    float    score_threshold = 0.25f;
    float    nms_threshold   = 0.45f;
    int      nms_top_k       = 500u;
    EChannelType type        = EChannelType::rgb;   // 模型输入通道类型
    EYoloType yolo_type      = EYoloType::yolov5;
} YoloParam;

}  // namespace lyn_param

namespace msf {

typedef struct {
    uint32_t x_offset;
    uint32_t y_offset;
    size_t   label;
} ImageInfo;

// 图像

typedef struct Image4Infer {
    lynsdk::LynData imgData;  // 图片数据缓存，作为模型输入
    ImageInfo imgInfo;  // 对应的图片信息，用于推理结果处理
} Image4Infer;

// 推理结果
typedef struct InferRes {
    lynsdk::CPUData inferData;  // 推理输出数据缓存
    ImageInfo imgInfo;  // 对应的图片信息，用于推理结果处理
} InferRes;

/**
 * @brief 根据Src:Size/Crop：Size/Stride,逐步返回裁切的Roi区域
 */
class Cutter {
  public:
    Cutter(size_t width, size_t height, size_t crop, size_t stride)
        : width_(width), height_(height), crop_(crop), stride_(stride){};

    /**
     * @brief  返回下一个ROI区域，用于切片
     * @param
     * @return false:区域裁剪完毕；
     */
    bool get_next(ImageInfo&);

  private:
    size_t     width_;
    size_t     height_;
    size_t     crop_;
    size_t     stride_;
    size_t     index_ = 0;
    std::mutex mutex_;
};

using namespace lynsdk::utils;
class YolovXProcessor : public IAlgorithmProcessor {
  public:
    YolovXProcessor();
    virtual ~YolovXProcessor() { Close(); };

    // IAlgorithmProcessor interface implementation
    GstFlowReturn ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) override;
    bool SupportsInPlace() const override { return true; }
    GstFlowReturn ProcessFrameIp(GstVideoFrame& frame) override;
    bool SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) override;
    
    // Property management methods (New property system)
    PropertyDefinitions GetPropertyDefinitions() const override;
    bool SetProperty(const std::string& name, const PropertyValue& value) override;
    PropertyValue GetProperty(const std::string& name) const override;

  private:
    /* data */
    std::vector<std::future<void>> task_ipe_;
    std::vector<std::future<void>> task_infer_;
    std::vector<std::future<void>> task_post_;
    std::vector<lynsdk::Model*>    models_;

    std::vector<lynsdk::Stream*> sendStreams_;
    std::vector<lynsdk::Stream*> recvStreams_;
    // std::vector<lynsdk::Stream*> ipeStreams_;
    std::vector<Detection> res_detect_;

    Queue<std::shared_ptr<Image4Infer>> qImage_;  // 预处理后数据
    Queue<std::shared_ptr<InferRes>>    qInferResult_;

    uint32_t    deviceId_;
    uint32_t    streamNum_;
    std::string model_path_;
    bool        draw_detections_;

    std::atomic<double>   frame_infer_ms_{0.0};
    std::atomic<uint64_t> frame_tile_count_{0};

  public:
    // protect preProcExit flag
    std::mutex mtxPreProcExit_;
    // protect inferExit flag
    std::mutex mtxInferExit_;

  private:
    bool InitLyn();

    void Close();

    void Predict(GstVideoFrame& frame);
};

}

#endif
