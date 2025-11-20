/* MSF Classifier MPS Processor Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "classifier_mps_processor.hpp"
#include "classification_meta.hpp"
#include "meta_factory.hpp"

#include <gst/gst.h>
#include <fstream>
#include <iostream>
#include <algorithm>

// Define GST element
DEFINE_GST_ALGORITHM_ELEMENT_WITH_PROPERTIES(
    msf::ClassifierMpsProcessor,
    "ImgClassifier",
    ImgClassifier,
    img_classifier,
    IMG_CLASSIFIER,
    "Image Classifier",
    "Filter/Video/Classifier",
    "Image classification with MPS acceleration",
    "MSF Project"
)

namespace msf {

#define MODEL_PATH_KEY      "model-path"
#define LABELS_FILE_KEY     "labels-file"
#define INPUT_SIZE_KEY      "input-size"
#define USE_MPS_KEY         "use-mps"

ClassifierMpsProcessor::ClassifierMpsProcessor()
    : model_path_(""),
      labels_file_(""),
      input_size_(224),
      use_mps_(true),
      device_(at::kCPU) {
    
    gst_video_info_init(&input_info_);
    gst_video_info_init(&output_info_);
}

GstFlowReturn ClassifierMpsProcessor::ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) {
    if (!model_loaded_) {
        if (!InitializeModel()) {
            GST_ERROR("Model not initialized");
            return GST_FLOW_ERROR;
        }
    }

    try {
        // 1. Convert to cv::Mat
        cv::Mat input_image = ConvertGstFrameToMat(in_frame);
        
        // 2. Preprocess
        at::Tensor input_tensor = PreprocessImage(input_image);
        
        // 3. Inference
        std::vector<torch::jit::IValue> inputs;
        inputs.emplace_back(input_tensor);
        
        at::Tensor output;
        {
            at::NoGradGuard no_grad;
            output = module_.forward(inputs).toTensor();
        }
        
        // 4. Postprocess (Argmax)
        // Move to CPU
        output = output.to(at::kCPU);
        // Softmax
        at::Tensor probs = torch::softmax(output, 1);
        // Get max
        auto result = probs.max(1);
        float confidence = std::get<0>(result).item<float>();
        int class_id = std::get<1>(result).item<int>();
        
        std::string label = "unknown";
        if (class_id >= 0 && class_id < (int)labels_.size()) {
            label = labels_[class_id];
        }
        
        GST_DEBUG("Classified: %d (%s), confidence: %.2f", class_id, label.c_str(), confidence);
        
        // 5. Create and attach ClassificationMeta
        // Note: ImageDirMeta from upstream will be automatically copied by
        // AlgorithmElementImpl::transform_frame via gst_buffer_copy_meta,
        // which calls the meta's transform function. We only need to add our own meta here.
        ClassificationMetaImpl cls_meta;
        cls_meta.class_id = class_id;
        cls_meta.label = label;
        cls_meta.confidence = confidence;
        
        if (!MetaFactory::AddMetaToBuffer(out_frame.buffer, cls_meta)) {
            GST_WARNING("Failed to add ClassificationMeta");
        }
        
        // 7. Copy image to out_frame (passthrough image)
        // If in_frame != out_frame buffer, we need to copy.
        // Or if ConvertMatToGstFrame does it.
        // If we didn't modify image, we should just copy input to output if they differ.
        // Since we want to push to sink, we just pass it through.
        // ConvertMatToGstFrame(input_image, out_frame); // This copies back.
        
        // Optimization: If we don't modify image, just copy buffer memory or assume base class handles it?
        // AlgorithmElement typically handles buffer allocation.
        // Here we just draw nothing, so we can just copy.
        ConvertMatToGstFrame(input_image, out_frame);

    } catch (const std::exception& e) {
        GST_ERROR("Inference failed: %s", e.what());
        return GST_FLOW_ERROR;
    }

    return GST_FLOW_OK;
}

GstFlowReturn ClassifierMpsProcessor::ProcessFrameIp(GstVideoFrame& frame) {
    if (!model_loaded_) {
        if (!InitializeModel()) {
            GST_ERROR("Model not initialized");
            return GST_FLOW_ERROR;
        }
    }

    try {
        // 1. Convert to cv::Mat (read-only, no modification needed)
        cv::Mat input_image = ConvertGstFrameToMat(frame);
        
        // 2. Preprocess
        at::Tensor input_tensor = PreprocessImage(input_image);
        
        // 3. Inference
        std::vector<torch::jit::IValue> inputs;
        inputs.emplace_back(input_tensor);
        
        at::Tensor output;
        {
            at::NoGradGuard no_grad;
            output = module_.forward(inputs).toTensor();
        }
        
        // 4. Postprocess (Argmax)
        // Move to CPU
        output = output.to(at::kCPU);
        // Softmax
        at::Tensor probs = torch::softmax(output, 1);
        // Get max
        auto result = probs.max(1);
        float confidence = std::get<0>(result).item<float>();
        int class_id = std::get<1>(result).item<int>();
        
        std::string label = "unknown";
        if (class_id >= 0 && class_id < (int)labels_.size()) {
            label = labels_[class_id];
        }
        
        GST_DEBUG("Classified: %d (%s), confidence: %.2f", class_id, label.c_str(), confidence);
        
        // 5. Create and attach ClassificationMeta
        // In in-place mode, buffer is the same, so ImageDirMeta already exists
        // We only need to add our own meta (ClassificationMeta)
        ClassificationMetaImpl cls_meta;
        cls_meta.class_id = class_id;
        cls_meta.label = label;
        cls_meta.confidence = confidence;
        
        if (!MetaFactory::AddMetaToBuffer(frame.buffer, cls_meta)) {
            GST_WARNING("Failed to add ClassificationMeta");
        }
        
        // Note: Image data is not modified (passthrough), so no need to write back
        // The frame buffer already contains the original image data
        
    } catch (const std::exception& e) {
        GST_ERROR("Inference failed: %s", e.what());
        return GST_FLOW_ERROR;
    }

    return GST_FLOW_OK;
}

bool ClassifierMpsProcessor::SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) {
    input_info_ = in_info;
    output_info_ = out_info;
    return true;
}

bool ClassifierMpsProcessor::InitializeModel() {
    try {
        if (model_path_.empty()) return false;

        module_ = torch::jit::load(model_path_);
        module_.eval();
        
        if (use_mps_) {
            try {
                device_ = at::Device(at::kMPS);
                GST_INFO("Using MPS device");
            } catch (const std::exception& e) {
                device_ = at::Device(at::kCPU);
                GST_WARNING("MPS not available, using CPU: %s", e.what());
            }
        } else {
            device_ = at::Device(at::kCPU);
        }
        
        module_.to(device_);
        
        LoadLabels();
        
        model_loaded_ = true;
        return true;
    } catch (const std::exception& e) {
        GST_ERROR("Failed to load model: %s", e.what());
        return false;
    }
}

void ClassifierMpsProcessor::LoadLabels() {
    labels_.clear();
    if (labels_file_.empty()) return;
    
    std::ifstream file(labels_file_);
    if (!file.is_open()) {
        GST_WARNING("Failed to open labels file: %s", labels_file_.c_str());
        return;
    }
    
    std::string line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back(); // Handle Windows line endings
        labels_.push_back(line);
    }
}

at::Tensor ClassifierMpsProcessor::PreprocessImage(const cv::Mat& image) {
    cv::Mat resized;
    cv::resize(image, resized, cv::Size(input_size_, input_size_));
    
    cv::Mat rgb;
    if (image.channels() == 3) {
        // Assuming input is BGR (OpenCV default)
        // But GstFrame might be RGB or BGR depending on caps.
        // ConvertGstFrameToMat handles that to BGR.
        // Model usually expects RGB.
        cv::cvtColor(resized, rgb, cv::COLOR_BGR2RGB);
    } else {
        cv::cvtColor(resized, rgb, cv::COLOR_GRAY2RGB);
    }
    
    rgb.convertTo(rgb, CV_32F, 1.0 / 255.0);
    
    // Normalize (standard ImageNet mean/std)
    // mean = [0.485, 0.456, 0.406], std = [0.229, 0.224, 0.225]
    // Or just 0-1 depending on model. Assuming 0-1 for now or simple normalization.
    // If TorchScript includes normalization layer, we just pass 0-1.
    
    at::Tensor tensor = at::from_blob(rgb.data, {input_size_, input_size_, 3}, at::kFloat);
    tensor = tensor.permute({2, 0, 1}); // HWC -> CHW
    tensor = tensor.unsqueeze(0);       // Batch dim
    tensor = tensor.to(device_);
    
    return tensor;
}

cv::Mat ClassifierMpsProcessor::ConvertGstFrameToMat(GstVideoFrame& frame) {
    GstVideoFormat format = GST_VIDEO_FRAME_FORMAT(&frame);
    int width = GST_VIDEO_FRAME_WIDTH(&frame);
    int height = GST_VIDEO_FRAME_HEIGHT(&frame);
    
    cv::Mat result;
    if (format == GST_VIDEO_FORMAT_RGB) {
        cv::Mat rgb(height, width, CV_8UC3, GST_VIDEO_FRAME_PLANE_DATA(&frame, 0), GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
        cv::cvtColor(rgb, result, cv::COLOR_RGB2BGR);
    } else if (format == GST_VIDEO_FORMAT_BGR) {
        result = cv::Mat(height, width, CV_8UC3, GST_VIDEO_FRAME_PLANE_DATA(&frame, 0), GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0)).clone();
    } else {
        // Handle GRAY8 etc if needed
        result = cv::Mat::zeros(height, width, CV_8UC3);
    }
    return result;
}

void ClassifierMpsProcessor::ConvertMatToGstFrame(const cv::Mat& mat, GstVideoFrame& frame) {
    GstVideoFormat format = GST_VIDEO_FRAME_FORMAT(&frame);
    int width = GST_VIDEO_FRAME_WIDTH(&frame);
    int height = GST_VIDEO_FRAME_HEIGHT(&frame);
    
    if (format == GST_VIDEO_FORMAT_RGB) {
        cv::Mat dst(height, width, CV_8UC3, GST_VIDEO_FRAME_PLANE_DATA(&frame, 0), GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
        cv::cvtColor(mat, dst, cv::COLOR_BGR2RGB);
    } else if (format == GST_VIDEO_FORMAT_BGR) {
        cv::Mat dst(height, width, CV_8UC3, GST_VIDEO_FRAME_PLANE_DATA(&frame, 0), GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
        mat.copyTo(dst);
    }
}

PropertyDefinitions ClassifierMpsProcessor::GetPropertyDefinitions() const {
    PropertyDefinitions defs;
    defs.emplace_back(MODEL_PATH_KEY, PROPERTY_TYPE_STRING, PropertyValue(""), "Path to TorchScript model");
    defs.emplace_back(LABELS_FILE_KEY, PROPERTY_TYPE_STRING, PropertyValue(""), "Path to labels file");
    defs.emplace_back(INPUT_SIZE_KEY, PROPERTY_TYPE_INTEGER, PropertyValue(224), "Input size");
    defs.emplace_back(USE_MPS_KEY, PROPERTY_TYPE_BOOLEAN, PropertyValue(true), "Use MPS acceleration");
    return defs;
}

bool ClassifierMpsProcessor::SetProperty(const std::string& name, const PropertyValue& value) {
    if (name == MODEL_PATH_KEY) {
        model_path_ = value.Get<std::string>();
        model_loaded_ = false; // Reload needed
    } else if (name == LABELS_FILE_KEY) {
        labels_file_ = value.Get<std::string>();
        LoadLabels();
    } else if (name == INPUT_SIZE_KEY) {
        input_size_ = value.Get<int>();
    } else if (name == USE_MPS_KEY) {
        use_mps_ = value.Get<bool>();
        model_loaded_ = false;
    } else {
        return false;
    }
    return true;
}

PropertyValue ClassifierMpsProcessor::GetProperty(const std::string& name) const {
    if (name == MODEL_PATH_KEY) return PropertyValue(model_path_);
    if (name == LABELS_FILE_KEY) return PropertyValue(labels_file_);
    if (name == INPUT_SIZE_KEY) return PropertyValue(input_size_);
    if (name == USE_MPS_KEY) return PropertyValue(use_mps_);
    return PropertyValue("");
}

} // namespace msf

