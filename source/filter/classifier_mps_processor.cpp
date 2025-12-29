/* MSF Classifier MPS Processor Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "classifier_mps_processor.hpp"


#include <gst/gst.h>
// #include <torch/torch.h>
#include <fstream>
#include <algorithm>
#include <cmath>
#include "meta/meta_classification.hpp"
#include "meta/meta_cls_feature.hpp"
#include "meta/meta_detect.hpp"
#include "meta/meta_factory.hpp"
#include "../../public/unit.hpp"
#include "../unit/deepsort/dataType.h"
#include "logger/msf_logger.hpp"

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
#define USE_DETECT_META_KEY "use-detect-meta"

ClassifierMpsProcessor::ClassifierMpsProcessor()
    : model_path_(""),
      labels_file_(""),
      input_size_(224),
      use_mps_(true),
      use_detect_meta_(false),
      device_(at::kCPU) {
}

GstFlowReturn ClassifierMpsProcessor::ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) {
    if (!model_loaded_) {
        if (!InitializeModel()) {
            GST_ERROR("Model not initialized");
            return GST_FLOW_ERROR;
        }
    }

    try {
        cv::Mat input_image = util::ConvertGstFrameToMat(in_frame);
        const int img_w = input_image.cols;
        const int img_h = input_image.rows;

        // If use_detect_meta_ and meta exists, build ROI batch; else use whole image
        std::vector<cv::Rect> rois;
        if (use_detect_meta_) {
            rois = BuildRoisFromMeta(in_frame.buffer, img_w, img_h);
        }

        std::vector<MetaClassificationImpl> cls_metas;
        MetaClsFeatureImpl cls_feat_meta;

        if (!rois.empty()) {
            // ROI batch path
            at::Tensor input_tensor = PreprocessRois(input_image, rois);
            auto lf = ForwardWithFeatures(input_tensor);
            at::Tensor logits = lf.first.to(at::kCPU);
            at::Tensor features = lf.second.to(at::kCPU);

            const int batch = logits.size(0);
            const int feat_len = features.dim() > 1 ? static_cast<int>(features.size(1)) : 0;
            cls_feat_meta.feature_count = batch;
            cls_feat_meta.features.resize(batch);

            auto probs = torch::softmax(logits, 1);
            auto max_res = probs.max(1);
            auto conf_acc = std::get<0>(max_res).to(at::kCPU);
            auto cls_acc = std::get<1>(max_res).to(at::kCPU);
            const float* conf_ptr = conf_acc.data_ptr<float>();
            const int64_t* cls_ptr = cls_acc.data_ptr<int64_t>();

            for (int i = 0; i < batch; ++i) {
                int class_id = static_cast<int>(cls_ptr[i]);
                float confidence = conf_ptr[i];
                std::string label = "unknown";
                if (class_id >= 0 && class_id < static_cast<int>(labels_.size())) {
                    label = labels_[class_id];
                }

                MetaClassificationImpl cls_meta;
                cls_meta.class_id = class_id;
                cls_meta.label = label;
                cls_meta.confidence = confidence;
                cls_metas.push_back(cls_meta);

                cls_feat_meta.features[i].class_id = class_id;
                cls_feat_meta.features[i].confidence = confidence;
                cls_feat_meta.features[i].feature.assign(k_feature_dim, 0.0f);
                if (feat_len > 0) {
                    auto feat_acc = features.accessor<float, 2>();
                    const int copy_dim = std::min(k_feature_dim, feat_len);
                    for (int j = 0; j < copy_dim; ++j) {
                        cls_feat_meta.features[i].feature[j] = feat_acc[i][j];
                    }
                }
            }
        } else {
            // Fallback to whole image
            at::Tensor input_tensor = PreprocessImage(input_image);
            auto lf = ForwardWithFeatures(input_tensor);
            at::Tensor logits = lf.first.to(at::kCPU);
            at::Tensor features = lf.second.to(at::kCPU);

            auto probs = torch::softmax(logits, 1);
            auto result = probs.max(1);
            float confidence = std::get<0>(result).item<float>();
            int class_id = std::get<1>(result).item<int>();
            std::string label = "unknown";
            if (class_id >= 0 && class_id < (int)labels_.size()) {
                label = labels_[class_id];
            }

            MetaClassificationImpl cls_meta;
            cls_meta.class_id = class_id;
            cls_meta.label = label;
            cls_meta.confidence = confidence;
            cls_metas.push_back(cls_meta);

            ClsFeatureObject obj;
            obj.class_id = class_id;
            obj.confidence = confidence;
            obj.feature.assign(k_feature_dim, 0.0f);
            if (features.dim() > 1 && features.size(1) > 0) {
                auto feat_acc = features.accessor<float, 2>();
                int copy_dim = std::min(k_feature_dim, (int)features.size(1));
                for (int j = 0; j < copy_dim; ++j) {
                    obj.feature[j] = feat_acc[0][j];
                }
            }
            cls_feat_meta.feature_count = 1;
            cls_feat_meta.features.clear();
            cls_feat_meta.features.push_back(std::move(obj));
        }

        // Attach metas
        for (auto& m : cls_metas) {
            if (!MetaFactory::AddMetaToBuffer(out_frame.buffer, m)) {
                GST_WARNING("Failed to add ClassificationMeta");
            }
        }

        if (!cls_feat_meta.features.empty()) {
            if (!MetaFactory::AddMetaToBuffer(out_frame.buffer, cls_feat_meta)) {
                GST_WARNING("Failed to add classification feature meta");
            }
        }

        // passthrough
        gst_video_frame_copy(&out_frame, &in_frame);
        return GST_FLOW_OK;
    } catch (const std::exception& e) {
        GST_ERROR("Inference failed: %s", e.what());
        return GST_FLOW_ERROR;
    }
}

GstFlowReturn ClassifierMpsProcessor::ProcessFrameIp(GstVideoFrame& frame) {
    if (!model_loaded_) {
        if (!InitializeModel()) {
            GST_ERROR("Model not initialized");
            return GST_FLOW_ERROR;
        }
    }

    try {
        cv::Mat input_image = util::ConvertGstFrameToMat(frame);
        const int img_w = input_image.cols;
        const int img_h = input_image.rows;

        std::vector<cv::Rect> rois;
        if (use_detect_meta_) {
            rois = BuildRoisFromMeta(frame.buffer, img_w, img_h);
        }

        std::vector<MetaClassificationImpl> cls_metas;
        MetaClsFeatureImpl cls_feat_meta;

        if (!rois.empty()) {
            at::Tensor input_tensor = PreprocessRois(input_image, rois);
            auto lf = ForwardWithFeatures(input_tensor);
            at::Tensor logits = lf.first.to(at::kCPU);
            at::Tensor features = lf.second.to(at::kCPU);

            const int batch = logits.size(0);
            const int feat_len = features.dim() > 1 ? static_cast<int>(features.size(1)) : 0;
            cls_feat_meta.feature_count = batch;
            cls_feat_meta.features.resize(batch);

            auto probs = torch::softmax(logits, 1);
            auto max_res = probs.max(1);
            auto conf_acc = std::get<0>(max_res).to(at::kCPU);
            auto cls_acc = std::get<1>(max_res).to(at::kCPU);
            const float* conf_ptr = conf_acc.data_ptr<float>();
            const int64_t* cls_ptr = cls_acc.data_ptr<int64_t>();
            for (int i = 0; i < batch; ++i) {
                int class_id = static_cast<int>(cls_ptr[i]);
                float confidence = conf_ptr[i];
                std::string label = "unknown";
                if (class_id >= 0 && class_id < static_cast<int>(labels_.size())) {
                    label = labels_[class_id];
                }

                MetaClassificationImpl cls_meta;
                cls_meta.class_id = class_id;
                cls_meta.label = label;
                cls_meta.confidence = confidence;
                cls_metas.push_back(cls_meta);

                cls_feat_meta.features[i].class_id = class_id;
                cls_feat_meta.features[i].confidence = confidence;
                cls_feat_meta.features[i].feature.assign(k_feature_dim, 0.0f);
                if (feat_len > 0) {
                    auto feat_acc = features.accessor<float, 2>();
                    const int copy_dim = std::min(k_feature_dim, feat_len);
                    for (int j = 0; j < copy_dim; ++j) {
                        cls_feat_meta.features[i].feature[j] = feat_acc[i][j];
                    }
                }
            }
        } else {
            at::Tensor input_tensor = PreprocessImage(input_image);
            auto lf = ForwardWithFeatures(input_tensor);
            at::Tensor logits = lf.first.to(at::kCPU);
            at::Tensor features = lf.second.to(at::kCPU);

            auto probs = torch::softmax(logits, 1);
            auto result = probs.max(1);
            float confidence = std::get<0>(result).item<float>();
            int class_id = std::get<1>(result).item<int>();
            std::string label = "unknown";
            if (class_id >= 0 && class_id < (int)labels_.size()) {
                label = labels_[class_id];
            }

            MetaClassificationImpl cls_meta;
            cls_meta.class_id = class_id;
            cls_meta.label = label;
            cls_meta.confidence = confidence;
            cls_metas.push_back(cls_meta);

            ClsFeatureObject obj;
            obj.class_id = class_id;
            obj.confidence = confidence;
            obj.feature.assign(k_feature_dim, 0.0f);
            if (features.dim() > 1 && features.size(1) > 0) {
                auto feat_acc = features.accessor<float, 2>();
                int copy_dim = std::min(k_feature_dim, (int)features.size(1));
                for (int j = 0; j < copy_dim; ++j) {
                    obj.feature[j] = feat_acc[0][j];
                }
            }
            cls_feat_meta.feature_count = 1;
            cls_feat_meta.features.clear();
            cls_feat_meta.features.push_back(std::move(obj));
        }

        for (auto& m : cls_metas) {
            if (!MetaFactory::AddMetaToBuffer(frame.buffer, m)) {
                GST_WARNING("Failed to add ClassificationMeta");
            }
        }
        if (!cls_feat_meta.features.empty()) {
            if (!MetaFactory::AddMetaToBuffer(frame.buffer, cls_feat_meta)) {
                GST_WARNING("Failed to add classification feature meta");
            }
        }

    } catch (const std::exception& e) {
        GST_ERROR("Inference failed: %s", e.what());
        return GST_FLOW_ERROR;
    }

    return GST_FLOW_OK;
}

bool ClassifierMpsProcessor::SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) {
    // Ensure output format matches input format (passthrough)
    out_info = in_info;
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
    if (image.channels() == 1) {
        // Model usually expects RGB.
        cv::cvtColor(resized, rgb, cv::COLOR_GRAY2RGB);
    }
    else { rgb = resized; }
    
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

std::pair<at::Tensor, at::Tensor> ClassifierMpsProcessor::ForwardWithFeatures(
    const at::Tensor& input_tensor) {
    std::vector<torch::jit::IValue> inputs;
    inputs.emplace_back(input_tensor);

    at::Tensor logits;
    at::Tensor features;

    {
        at::NoGradGuard no_grad;
        auto output_iv = module_.forward(inputs);
        if (output_iv.isTuple()) {
            auto elems = output_iv.toTuple()->elements();
            if (!elems.empty() && elems[0].isTensor()) {
                logits = elems[0].toTensor();
            }
            if (elems.size() > 1 && elems[1].isTensor()) {
                features = elems[1].toTensor();
            }
        } else if (output_iv.isTensor()) {
            logits = output_iv.toTensor();
        }
    }

    // Fallback: try forward_features() if features not provided
    if (!features.defined()) {
        auto feature_method = module_.find_method("forward_features");
        if (feature_method.has_value()) {
            auto fv = module_.run_method("forward_features", input_tensor);
            if (fv.isTensor()) {
                features = fv.toTensor();
            }
        }
    }

    // If still missing, reuse logits as placeholder
    if (!features.defined()) {
        features = logits;
        FILTER_INFO("features fallback to logits as placeholder");
    }

    // Collapse to [N, C]
    if (features.dim() == 4) {
        features = at::adaptive_avg_pool2d(features, {1, 1})
                       .reshape({features.size(0), features.size(1)});
    } else if (features.dim() > 2) {
        features = features.view({features.size(0), -1});
    } else if (features.dim() == 1) {
        features = features.unsqueeze(0);
    }

    // L2 normalize along channel
    auto norm = features.norm(2, 1, true).clamp_min(1e-12);
    features = features / norm;

    return {logits, features};
}

std::vector<cv::Rect> ClassifierMpsProcessor::BuildRoisFromMeta(GstBuffer* buffer, int img_w, int img_h) {
    std::vector<cv::Rect> rois;
    auto meta_opt = MetaFactory::GetMetaFromBuffer<MetaDetectImpl>(buffer);
    if (!meta_opt.has_value()) {
        return rois;
    }
    const auto& det = meta_opt.value();
    rois.reserve(det.detects.size());
    for (const auto& d : det.detects) {
        int x = static_cast<int>(std::round(d.bbox[0]));
        int y = static_cast<int>(std::round(d.bbox[1]));
        int w = static_cast<int>(std::round(d.bbox[2]));
        int h = static_cast<int>(std::round(d.bbox[3]));
        x = std::max(0, std::min(x, img_w - 1));
        y = std::max(0, std::min(y, img_h - 1));
        if (w <= 0 || h <= 0) {
            continue;
        }
        if (x + w > img_w) w = img_w - x;
        if (y + h > img_h) h = img_h - y;
        if (w <= 1 || h <= 1) {
            continue;
        }
        rois.emplace_back(x, y, w, h);
    }
    return rois;
}

at::Tensor ClassifierMpsProcessor::PreprocessRois(const cv::Mat& image, const std::vector<cv::Rect>& rois) {
    std::vector<at::Tensor> tensors;
    tensors.reserve(rois.size());
    for (const auto& r : rois) {
        cv::Rect safe = r & cv::Rect(0, 0, image.cols, image.rows);
        if (safe.width <= 0 || safe.height <= 0) {
            continue;
        }
        cv::Mat crop = image(safe).clone();
        cv::resize(crop, crop, cv::Size(input_size_, input_size_));
        cv::Mat rgb;
        if (crop.channels() == 1) {
            cv::cvtColor(crop, rgb, cv::COLOR_GRAY2RGB);
        } else {
            rgb = crop;
        }
        rgb.convertTo(rgb, CV_32F, 1.0 / 255.0);
        at::Tensor t = at::from_blob(rgb.data, {input_size_, input_size_, 3}, at::kFloat).clone();
        t = t.permute({2, 0, 1}).unsqueeze(0);
        tensors.push_back(t);
    }
    if (tensors.empty()) {
        return at::Tensor();
    }
    at::Tensor batch = at::cat(tensors, 0);
    return batch.to(device_);
}

PropertyDefinitions ClassifierMpsProcessor::GetPropertyDefinitions() const {
    PropertyDefinitions defs;
    defs.emplace_back(MODEL_PATH_KEY, PROPERTY_TYPE_STRING, PropertyValue(""), "Path to TorchScript model");
    defs.emplace_back(LABELS_FILE_KEY, PROPERTY_TYPE_STRING, PropertyValue(""), "Path to labels file");
    defs.emplace_back(INPUT_SIZE_KEY, PROPERTY_TYPE_INTEGER, PropertyValue(224), "Input size");
    defs.emplace_back(USE_MPS_KEY, PROPERTY_TYPE_BOOLEAN, PropertyValue(true), "Use MPS acceleration");
    defs.emplace_back(USE_DETECT_META_KEY, PROPERTY_TYPE_BOOLEAN, PropertyValue(false),
                      "Use upstream detection meta to classify ROIs");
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
    } else if (name == USE_DETECT_META_KEY) {
        use_detect_meta_ = value.Get<bool>();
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
    if (name == USE_DETECT_META_KEY) return PropertyValue(use_detect_meta_);
    return PropertyValue("");
}

} // namespace msf

