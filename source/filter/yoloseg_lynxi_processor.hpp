/* MSF YOLOv8-Seg Processor for Lynxi - Header
 * Copyright (C) 2025 MSF Project
 */

#ifndef __yoloseg_lynxi_processor_HPP__
#define __yoloseg_lynxi_processor_HPP__

#include <cstdint>
#include <memory>
#include <opencv2/opencv.hpp>
#include <string>
#include <vector>

#include <gst/video/video.h>

#include "algorithm_element.hpp"
#include "algorithm_factory.hpp"
#include "algorithm_processor.hpp"
#include "environment.h"
#include "func.h"
#include "lynsdk.hpp"

namespace msf {

// 分割结果结构体
struct SegmentationResult {
    cv::Rect2f bbox;
    float      confidence;
    int        class_id;
    cv::Mat    mask;  // 单通道掩码，0/255
};

// 分割输出效果模式
enum class SegEffectMode { ShowMask, AddMask, AddMaskInv };

// YOLOv8-Seg Lynxi 分割处理器
class YoloSegLynxiProcessor : public IAlgorithmProcessor {
  public:
    // 构造函数
    YoloSegLynxiProcessor();
    // 析构函数
    virtual ~YoloSegLynxiProcessor();

    // 处理单帧（非就地）
    GstFlowReturn ProcessFrame(GstVideoFrame& in_frame,
                               GstVideoFrame& out_frame) override;
    // 是否支持就地处理
    bool SupportsInPlace() const override { return allow_in_place_; }
    // 就地处理单帧
    GstFlowReturn ProcessFrameIp(GstVideoFrame& frame) override;
    // 配置输入输出信息
    bool SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) override;

    // 属性定义
    PropertyDefinitions GetPropertyDefinitions() const override;
    // 设置属性
    bool SetProperty(const std::string&   name,
                     const PropertyValue& value) override;
    // 获取属性
    PropertyValue GetProperty(const std::string& name) const override;

  private:
    struct PreprocessResult {
        float    scale = 1.0F;
        int      pad_x = 0;
        int      pad_y = 0;
        cv::Size new_size;
        cv::Size original_size;
    };

    // 初始化模型
    bool InitializeModel();
    // 清理资源
    void Close();
    // 将Gst帧转换为BGR Mat
    cv::Mat ConvertGstFrameToBgr(GstVideoFrame& frame);
    // 将Mat写回Gst帧
    void ConvertMatToGstFrame(const cv::Mat& mat, GstVideoFrame& frame);
    // 图像预处理
    PreprocessResult PreprocessImage(const cv::Mat& image,
                                     lynsdk::LynData& input_data);
    // 输出后处理
    std::vector<SegmentationResult> PostprocessOutput(
        const lynsdk::LynData& output_data, const PreprocessResult& prep);
    // 生成单实例掩码
    cv::Mat GenerateMask(const std::vector<float>& proto_masks,
                         const std::vector<float>& mask_coeffs,
                         const SegmentationResult& det,
                         const PreprocessResult&   prep,
                         int                       proto_width,
                         int                       proto_height);
    // 组合显示效果
    cv::Mat ComposeShowMask(const cv::Mat&                         base,
                            const std::vector<SegmentationResult>& detections);
    // 聚合掩码
    cv::Mat BuildCombinedMask(
        const cv::Size&                        size,
        const std::vector<SegmentationResult>& detections);
    // 解析 effect 属性
    SegEffectMode ParseEffect(const std::string& effect_str) const;
    // effect 转字符串
    std::string EffectToString(SegEffectMode mode) const;
    // IoU 计算
    float CalculateIou(const cv::Rect2f& a, const cv::Rect2f& b) const;
    // 读取 COCO 类别名
    std::vector<std::string> GetCocoClassNames();

    // 属性
    std::string   model_path_;
    int           input_size_;
    float         conf_threshold_;
    float         nms_threshold_;
    uint32_t      device_id_;
    SegEffectMode effect_mode_;

    // 状态
    bool model_initialized_;
    bool allow_in_place_;

    // Lynxi 资源
    lynsdk::Model*  model_;
    lynsdk::Stream* send_stream_;
    lynsdk::Stream* recv_stream_;

    // 数据
    std::vector<std::string> class_names_;
};

}  // namespace msf

#endif /* __yoloseg_lynxi_processor_HPP__ */

