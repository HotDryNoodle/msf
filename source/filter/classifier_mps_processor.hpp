/* MSF Classifier MPS Processor
 * Copyright (C) 2025 MSF Project
 */

#ifndef __CLASSIFIER_MPS_PROCESSOR_HPP__
#define __CLASSIFIER_MPS_PROCESSOR_HPP__

#include "algorithm_processor.hpp"
#include "algorithm_element.hpp"
#include <torch/script.h>
#include <opencv2/opencv.hpp>
#include <string>
#include <vector>

namespace msf {

class ClassifierMpsProcessor : public IAlgorithmProcessor {
public:
    ClassifierMpsProcessor();
    ~ClassifierMpsProcessor() override = default;

    GstFlowReturn ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) override;
    bool SupportsInPlace() const override { return true; }
    GstFlowReturn ProcessFrameIp(GstVideoFrame& frame) override;
    bool SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) override;
    
    // Property management
    bool SetProperty(const std::string& name, const PropertyValue& value) override;
    PropertyValue GetProperty(const std::string& name) const override;
    PropertyDefinitions GetPropertyDefinitions() const override;

private:
    bool InitializeModel();
    void LoadLabels();
    at::Tensor PreprocessImage(const cv::Mat& image);
    std::pair<at::Tensor, at::Tensor> ForwardWithFeatures(const at::Tensor& input_tensor);
    at::Tensor PreprocessRois(const cv::Mat& image, const std::vector<cv::Rect>& rois);
    std::vector<cv::Rect> BuildRoisFromMeta(GstBuffer* buffer, int img_w, int img_h);
    
    // Config
    std::string model_path_;
    std::string labels_file_;
    int input_size_;
    bool use_mps_;
    bool use_detect_meta_;

    // State
    torch::jit::script::Module module_;
    at::Device device_;
    std::vector<std::string> labels_;
    bool model_loaded_ = false;
};

} // namespace msf

#endif // __CLASSIFIER_MPS_PROCESSOR_HPP__

