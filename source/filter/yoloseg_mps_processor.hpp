/* MSF YOLOv8-Seg Processor - Segmentation Algorithm
 * Copyright (C) 2025 MSF Project
 */

#ifndef __yoloseg_mps_processor_HPP__
#define __yoloseg_mps_processor_HPP__

#include <torch/script.h>

#include <cstdint>
#include <memory>
#include <opencv2/opencv.hpp>
#include <string>
#include <vector>

#include "algorithm_element.hpp"
#include "algorithm_factory.hpp"
#include "algorithm_processor.hpp"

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

// YOLOv8-Seg 分割处理器
class YoloSegProcessor : public IAlgorithmProcessor {
  public:
    YoloSegProcessor();
    virtual ~YoloSegProcessor() = default;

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
        at::Tensor tensor;
        float      scale = 1.0F;
        int        pad_x = 0;
        int        pad_y = 0;
        cv::Size   new_size;
        cv::Size   original_size;
    };

    // 初始化模型
    bool InitializeModel();
    // 将Gst帧转换为Mat
    cv::Mat ConvertGstFrameToMat(GstVideoFrame& frame);
    // 将Mat写回Gst帧
    void ConvertMatToGstFrame(const cv::Mat& mat, GstVideoFrame& frame);
    // 图像预处理
    PreprocessResult PreprocessImage(const cv::Mat& image);
    // 输出后处理
    std::vector<SegmentationResult> PostprocessOutput(
        const at::IValue& output_value, const PreprocessResult& prep);
    // 生成单实例掩码
    cv::Mat GenerateMask(const at::Tensor&         proto_masks,
                         const std::vector<float>& mask_coeffs,
                         const SegmentationResult& det,
                         const PreprocessResult&   prep);
    // 组合显示效果
    cv::Mat ComposeShowMask(const cv::Mat&                         base,
                            const std::vector<SegmentationResult>& detections);
    // 聚合掩码
    cv::Mat BuildCombinedMask(
        const cv::Size&                        size,
        const std::vector<SegmentationResult>& detections);

    // 属性
    std::string   model_path_;
    int           input_size_;
    float         conf_threshold_;
    float         nms_threshold_;
    bool          use_mps_;
    SegEffectMode effect_mode_;

    // 状态
    bool model_initialized_;
    bool allow_in_place_;

    // 模型相关
    torch::jit::script::Module module_;
    at::Device                 device_;
    at::Tensor                 proto_cache_;
    std::vector<std::string>   class_names_;
};

}  // namespace msf

#endif /* __yoloseg_mps_processor_HPP__ */





