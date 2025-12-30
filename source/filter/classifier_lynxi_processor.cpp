/* MSF Classifier Lynxi Processor Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "classifier_lynxi_processor.hpp"
#include "meta/meta_cls_feature.hpp"
#include "meta/meta_detect.hpp"
#include "meta/meta_factory.hpp"
#include "unit.hpp"
#include "../unit/deepsort/dataType.h"

#include <gst/gst.h>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <limits>

// Lynxi headers for type conversion
#include "typeConv.h"

// Define GST element
DEFINE_GST_ALGORITHM_ELEMENT_WITH_PROPERTIES(
    msf::ClassifierLynxiProcessor,
    "ImgClassifier",
    ImgClassifier,
    img_classifier,
    IMG_CLASSIFIER,
    "Image Classifier (Lynxi)",
    "Filter/Video/Classifier",
    "Image classification with Lynxi NPU acceleration",
    "MSF Project"
)

namespace msf {

#define MODEL_PATH_KEY      "model-path"
#define LABELS_FILE_KEY     "labels-file"
#define INPUT_SIZE_KEY      "input-size"
#define PREPROCESS_TYPE_KEY "preprocess-type"
#define DEVICE_ID_KEY       "device-id"
#define USE_DETECT_META_KEY "use-detect-meta"

ClassifierLynxiProcessor::ClassifierLynxiProcessor()
    : model_path_(""),
      labels_file_(""),
      input_size_(224),
      pre_process_type_(PreProcessType::RESIZE),
      use_detect_meta_(false),
      model_loaded_(false),
      device_id_(1),
      send_stream_(nullptr),
      recv_stream_(nullptr),
      model_(nullptr) { }

bool ClassifierLynxiProcessor::SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) {
    if (GST_VIDEO_INFO_FORMAT(&in_info) == GST_VIDEO_INFO_FORMAT(&out_info)) {
        return true;
    }
    else return false;
}

bool ClassifierLynxiProcessor::InitializeModels() {
    try {
        GST_INFO("Initializing Classifier models with Lynxi acceleration...");
        
        if (model_path_.empty()) {
            GST_ERROR("Model path is empty");
            return false;
        }
        
        // 1. Create Lynxi context
        GST_INFO("Creating Lynxi context for device %d", device_id_);
        bool init_res = true;
        Environment::GetInstance()->createContext(
            device_id_,
            [this, &init_res](lynStream_t stream, ErrorMsg&& msg) {
                GST_ERROR("Lynxi stream{ptr:%p} error on device %d: %s (module: %s, code: %d, function: %s)",
                         stream, device_id_,
                         msg.err_msg.c_str(), msg.err_module.c_str(), msg.err_code, msg.err_function.c_str());
                init_res = false;
            });
        
        if (!init_res) {
            GST_ERROR("Failed to create Lynxi context");
            return false;
        }
        
        Environment::GetInstance()->setContext(device_id_);
        
        // 2. Load classification model
        GST_INFO("Loading classification model: %s", model_path_.c_str());
        model_ = new lynsdk::Model(model_path_);
        auto model_desc = model_->get_model_desc();
        
        if (model_desc.input.empty()) {
            GST_ERROR("Model input is empty");
            delete model_;
            model_ = nullptr;
            Environment::GetInstance()->destroyContext(device_id_);
            return false;
        }
        
        GST_INFO("Classification model loaded: input=%zux%zu, batch=%zu",
                 static_cast<size_t>(model_desc.input[0].dims.size() >= 3 ? model_desc.input[0].dims[2] : 0),
                 static_cast<size_t>(model_desc.input[0].dims.size() >= 2 ? model_desc.input[0].dims[1] : 0),
                 static_cast<size_t>(model_->get_batch_size()));
        
        // Update input_size from model if available
        if (model_desc.input.size() > 0 && model_desc.input[0].dims.size() >= 3) {
            input_size_ = model_desc.input[0].dims[2];
            GST_INFO("Updated input_size from model: %d", input_size_);
        }
        
        // 3. Create inference streams
        GST_INFO("Creating inference streams...");
        send_stream_ = new lynsdk::Stream();
        recv_stream_ = new lynsdk::Stream();
        
        // 4. Load labels
        LoadLabels();
        
        model_loaded_ = true;
        GST_INFO("Classifier models initialized successfully");
        GST_INFO("   Model: %s", model_path_.c_str());
        GST_INFO("   Labels file: %s", labels_file_.c_str());
        GST_INFO("   Input size: %dx%d", input_size_, input_size_);
        GST_INFO("   Number of classes: %zu", labels_.size());
        
        return true;
        
    } catch (const std::exception& e) {
        GST_ERROR("Failed to initialize Classifier models: %s", e.what());
        
        // Clean up on error
        if (model_) {
            delete model_;
            model_ = nullptr;
        }
        if (send_stream_) {
            delete send_stream_;
            send_stream_ = nullptr;
        }
        if (recv_stream_) {
            delete recv_stream_;
            recv_stream_ = nullptr;
        }
        try {
            Environment::GetInstance()->destroyContext(device_id_);
        } catch (...) {
            // Ignore cleanup errors
        }
        
        return false;
    }
}

void ClassifierLynxiProcessor::LoadLabels() {
    labels_.clear();
    if (labels_file_.empty()) {
        GST_WARNING("Labels file path is empty");
        return;
    }
    
    std::ifstream file(labels_file_);
    if (!file.is_open()) {
        GST_WARNING("Failed to open labels file: %s", labels_file_.c_str());
        return;
    }
    
    std::string line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back(); // Handle Windows line endings
        }
        if (!line.empty()) {
            labels_.push_back(line);
        }
    }
    
    GST_INFO("Loaded %zu labels from %s", labels_.size(), labels_file_.c_str());
}

void ClassifierLynxiProcessor::PreprocessForClassification(const cv::Mat& image, lynsdk::LynData& input_data) {
    cv::Mat processed_image;
    const auto& model_desc = model_->get_model_desc();
    
    // Get input image channels (1 or 3) model_desc.input[0].dims[3]
    int input_channels = image.channels();
    int out_type = CV_8UC3;     //defalut type
    if(model_desc.input[0].dims.size() >= 4){
        out_type = (model_desc.input[0].dims[3] == 1) ? CV_8UC1 : CV_8UC3;
    }
    cv::Mat img_channel_adapt;
    // 通道数不对要进行匹配
    if( input_channels != CV_MAT_CN(out_type) ){
        cv::cvtColor(image, img_channel_adapt, CV_MAT_CN(out_type) == 1 ? cv::COLOR_RGB2GRAY : cv::COLOR_GRAY2RGB);
    }
    else{
        img_channel_adapt = image;
    }

    switch (pre_process_type_) {
        case PreProcessType::RESIZE: {
            // Simple resize to input_size x input_size (preserves channels)
            cv::resize(img_channel_adapt, processed_image, cv::Size(input_size_, input_size_));
            break;
        }
        case PreProcessType::PADDING: {
            // Not typically used for classification, but keep for compatibility
            processed_image = cv::Mat::zeros(input_size_, input_size_, out_type);
            int pad_x = (input_size_ - image.cols) / 2;
            int pad_y = (input_size_ - image.rows) / 2;
            if (pad_x >= 0 && pad_y >= 0 && image.cols <= input_size_ && image.rows <= input_size_) {
                img_channel_adapt.copyTo(processed_image(cv::Rect(pad_x, pad_y, image.cols, image.rows)));
            } else {
                cv::resize(img_channel_adapt, processed_image, cv::Size(input_size_, input_size_));
            }
            break;
        }
        case PreProcessType::PADDING_RESIZE: {
            // Letterbox resize with padding (maintain aspect ratio)
            float scale = std::min(static_cast<float>(input_size_) / image.cols,
                                  static_cast<float>(input_size_) / image.rows);
            
            int new_width = static_cast<int>(image.cols * scale);
            int new_height = static_cast<int>(image.rows * scale);
            
            cv::Mat resized_image;
            cv::resize(img_channel_adapt, resized_image, cv::Size(new_width, new_height));
            
            // Create padded image (preserves channels)
            processed_image = cv::Mat::zeros(input_size_, input_size_, out_type);
            int pad_x = (input_size_ - new_width) / 2;
            int pad_y = (input_size_ - new_height) / 2;
            resized_image.copyTo(processed_image(cv::Rect(pad_x, pad_y, new_width, new_height)));
            break;
        }
        default: {
            // Default to resize (preserves channels)
            cv::resize(img_channel_adapt, processed_image, cv::Size(input_size_, input_size_));
            break;
        }
    }
    
    // Copy data to Lynxi device memory
    // Lynxi expects data in HWC format (height, width, channels)
    size_t image_size = input_size_ * input_size_ * CV_MAT_CN(out_type);
    lynMemcpy(input_data.pointer(), processed_image.ptr(), image_size, ClientToServer);
    
    GST_INFO("Classification preprocessing: original=%dx%dx%d, processed=%dx%dx%d, type=%d",
                image.cols, image.rows, input_channels, input_size_, input_size_, CV_MAT_CN(out_type), static_cast<int>(pre_process_type_));
}

ClassifierLynxiProcessor::ClassificationResult 
ClassifierLynxiProcessor::PostprocessForClassification(lynsdk::LynData& output_data) {
    ClassificationResult result;
    result.class_id = -1;
    result.label = "unknown";
    result.confidence = 0.0f;
    
    // Move output to CPU for processing
    lynsdk::CPUData cpu_output(model_->get_outputs_size(), 1);
    output_data.read(cpu_output);
    
    // Get output tensor dimensions
    auto model_desc = model_->get_model_desc();
    if (model_desc.output.empty()) {
        GST_ERROR("Model output is empty");
        return result;
    }
    
    auto& output_desc = model_desc.output[0];
    size_t num_classes = output_desc.dims.back(); // Last dimension is number of classes
    
    // Read output data - assuming int16_t (half float) format
    const int16_t* output_ptr = reinterpret_cast<const int16_t*>(cpu_output.pointer());
    
    // Convert half float to float and find max (output is already confidence, no softmax needed)
    float max_confidence = -std::numeric_limits<float>::max();
    int max_idx = 0;
    
    for (size_t i = 0; i < num_classes; ++i) {
        float confidence = COMMON::half2float(output_ptr[i]);
        if (confidence > max_confidence) {
            max_confidence = confidence;
            max_idx = static_cast<int>(i);
        }
    }
    
    result.class_id = max_idx;
    result.confidence = max_confidence;
    
    // Get label from labels_ vector
    if (max_idx >= 0 && max_idx < static_cast<int>(labels_.size())) {
        result.label = labels_[max_idx];
    } else {
        result.label = "unknown";
    }
    
    GST_DEBUG("Post-processing: class_id=%d, label=%s, confidence=%.4f",
              result.class_id, result.label.c_str(), result.confidence);
    
    return result;
}

GstFlowReturn ClassifierLynxiProcessor::ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) {
    if (!model_loaded_) {
        if (!InitializeModels()) {
            GST_ERROR("Model not initialized");
            return GST_FLOW_ERROR;
        }
    }
    
    try {
        // 1. Convert to cv::Mat
        cv::Mat input_image = util::ConvertGstFrameToMat(in_frame);
        const int img_w = input_image.cols;
        const int img_h = input_image.rows;

        // 2. Build ROI list if needed
        std::vector<cv::Rect> rois;
        if (use_detect_meta_) {
            rois = BuildRoisFromMeta(in_frame.buffer, img_w, img_h);
        }

        // 3. Classification and feature meta
        MetaClsFeatureImpl cls_feat_meta;

        Environment::GetInstance()->setContext(device_id_);

        if (!rois.empty()) {
            // ROI path: loop each ROI (single inference per ROI)
            cls_feat_meta.features.reserve(rois.size());
            for (const auto& r : rois) {
                cv::Rect safe = r & cv::Rect(0, 0, input_image.cols, input_image.rows);
                if (safe.width <= 0 || safe.height <= 0) {
                    continue;
                }

                cv::Mat crop = input_image(safe).clone();

                lynsdk::LynData input_data(model_->get_inputs_size(), 1);
                PreprocessForClassification(crop, input_data);

                lynsdk::LynData output_data(model_->get_outputs_size(), 1);
                model_->predict(*send_stream_, *recv_stream_, input_data, output_data);
                send_stream_->wait();
                recv_stream_->wait();

                ClassificationResult result = PostprocessForClassification(output_data);

                ClsFeatureObject obj;
                obj.class_id   = result.class_id;
                obj.confidence = result.confidence;
                obj.feature.assign(k_feature_dim, 0.0f);

                cls_feat_meta.features.push_back(std::move(obj));
            }
        } else {
            // Whole image path
            lynsdk::LynData input_data(model_->get_inputs_size(), 1);
            PreprocessForClassification(input_image, input_data);

            lynsdk::LynData output_data(model_->get_outputs_size(), 1);
            model_->predict(*send_stream_, *recv_stream_, input_data, output_data);
            send_stream_->wait();
            recv_stream_->wait();

            ClassificationResult result = PostprocessForClassification(output_data);

            ClsFeatureObject obj;
            obj.class_id   = result.class_id;
            obj.confidence = result.confidence;
            obj.feature.assign(k_feature_dim, 0.0f);

            cls_feat_meta.features.push_back(std::move(obj));
        }

        cls_feat_meta.feature_count = cls_feat_meta.features.size();

        if (!cls_feat_meta.features.empty()) {
            if (!MetaFactory::AddMetaToBuffer(out_frame.buffer, cls_feat_meta)) {
                GST_WARNING("Failed to add classification feature meta");
            }
        }

        // 4. Copy image to out_frame (passthrough image)
        util::ConvertMatToGstFrame(input_image, out_frame);
        
    } catch (const std::exception& e) {
        GST_ERROR("Classification processing failed: %s", e.what());
        return GST_FLOW_ERROR;
    }
    
    return GST_FLOW_OK;
}

GstFlowReturn ClassifierLynxiProcessor::ProcessFrameIp(GstVideoFrame& frame) {
    if (!model_loaded_) {
        if (!InitializeModels()) {
            GST_ERROR("Model not initialized");
            return GST_FLOW_ERROR;
        }
    }
    
    try {
        // 1. Convert to cv::Mat (read-only, no modification needed)
        cv::Mat input_image = util::ConvertGstFrameToMat(frame);
        const int img_w = input_image.cols;
        const int img_h = input_image.rows;

        // 2. Build ROI list if needed
        std::vector<cv::Rect> rois;
        if (use_detect_meta_) {
            rois = BuildRoisFromMeta(frame.buffer, img_w, img_h);
        }

        // 3. Classification and feature meta
        MetaClsFeatureImpl cls_feat_meta;
        Environment::GetInstance()->setContext(device_id_);

        if (!rois.empty()) {
            cls_feat_meta.features.reserve(rois.size());
            for (const auto& r : rois) {
                cv::Rect safe = r & cv::Rect(0, 0, input_image.cols, input_image.rows);
                if (safe.width <= 0 || safe.height <= 0) {
                    continue;
                }
                cv::Mat crop = input_image(safe).clone();

                lynsdk::LynData input_data(model_->get_inputs_size(), 1);
                PreprocessForClassification(crop, input_data);

                lynsdk::LynData output_data(model_->get_outputs_size(), 1);
                model_->predict(*send_stream_, *recv_stream_, input_data, output_data);
                send_stream_->wait();
                recv_stream_->wait();

                ClassificationResult result = PostprocessForClassification(output_data);

                ClsFeatureObject obj;
                obj.class_id   = result.class_id;
                obj.confidence = result.confidence;
                obj.feature.assign(k_feature_dim, 0.0f);

                cls_feat_meta.features.push_back(std::move(obj));
            }
        } else {
            lynsdk::LynData input_data(model_->get_inputs_size(), 1);
            PreprocessForClassification(input_image, input_data);

            lynsdk::LynData output_data(model_->get_outputs_size(), 1);
            model_->predict(*send_stream_, *recv_stream_, input_data, output_data);
            send_stream_->wait();
            recv_stream_->wait();

            ClassificationResult result = PostprocessForClassification(output_data);

            ClsFeatureObject obj;
            obj.class_id   = result.class_id;
            obj.confidence = result.confidence;
            obj.feature.assign(k_feature_dim, 0.0f);

            cls_feat_meta.features.push_back(std::move(obj));
        }

        cls_feat_meta.feature_count = cls_feat_meta.features.size();

        if (!cls_feat_meta.features.empty()) {
            if (!MetaFactory::AddMetaToBuffer(frame.buffer, cls_feat_meta)) {
                GST_WARNING("Failed to add classification feature meta");
            }
        }
        
    } catch (const std::exception& e) {
        GST_ERROR("Classification processing failed: %s", e.what());
        return GST_FLOW_ERROR;
    }
    
    return GST_FLOW_OK;
}

void ClassifierLynxiProcessor::Close() {
    if (!model_loaded_) {
        return;
    }
    
    Environment::GetInstance()->setContext(device_id_);
    
    // Wait and close all streams
    if (send_stream_) {
        send_stream_->wait_and_close();
        delete send_stream_;
        send_stream_ = nullptr;
    }
    if (recv_stream_) {
        recv_stream_->wait_and_close();
        delete recv_stream_;
        recv_stream_ = nullptr;
    }
    
    // Delete model
    if (model_) {
        delete model_;
        model_ = nullptr;
    }
    
    // Destroy context
    Environment::GetInstance()->destroyContext(device_id_);
    
    model_loaded_ = false;
}

PropertyDefinitions ClassifierLynxiProcessor::GetPropertyDefinitions() const {
    PropertyDefinitions defs;
    defs.emplace_back(MODEL_PATH_KEY, PROPERTY_TYPE_STRING, PropertyValue(""), "Path to Lynxi classification model");
    defs.emplace_back(LABELS_FILE_KEY, PROPERTY_TYPE_STRING, PropertyValue(""), "Path to labels file");
    defs.emplace_back(INPUT_SIZE_KEY, PROPERTY_TYPE_INTEGER, PropertyValue(224), "Input size");
    defs.emplace_back(PREPROCESS_TYPE_KEY, PROPERTY_TYPE_INTEGER, PropertyValue(static_cast<int>(PreProcessType::RESIZE)), 
                      "Preprocess type (0=PADDING, 1=RESIZE, 2=PADDING_RESIZE)");
    PropertyDefinition device_def(DEVICE_ID_KEY, PROPERTY_TYPE_INTEGER, PropertyValue(0),
                                  "Lynxi device id (0 or 1)");
    device_def.min_value = Optional<PropertyValue>(PropertyValue(0));
    device_def.max_value = Optional<PropertyValue>(PropertyValue(1));
    defs.emplace_back(device_def);

    PropertyDefinition use_detect_def(USE_DETECT_META_KEY, PROPERTY_TYPE_BOOLEAN, PropertyValue(false),
                                      "Use upstream detection meta to classify ROIs");
    defs.emplace_back(use_detect_def);
    return defs;
}

bool ClassifierLynxiProcessor::SetProperty(const std::string& name, const PropertyValue& value) {
    if (name == MODEL_PATH_KEY) {
        model_path_ = value.Get<std::string>();
        model_loaded_ = false; // Reload needed
    } else if (name == LABELS_FILE_KEY) {
        labels_file_ = value.Get<std::string>();
        LoadLabels();
    } else if (name == INPUT_SIZE_KEY) {
        input_size_ = value.Get<int>();
    } else if (name == PREPROCESS_TYPE_KEY) {
        int type_value = value.Get<int>();
        if (type_value >= 0 && type_value <= 2) {
            pre_process_type_ = static_cast<PreProcessType>(type_value);
        } else {
            GST_WARNING("Invalid preprocess type value: %d, using RESIZE", type_value);
            pre_process_type_ = PreProcessType::RESIZE;
        }
    } else if (name == DEVICE_ID_KEY) {
        uint32_t new_id = static_cast<uint32_t>(value.Get<int>());
        if (new_id != device_id_) {
            device_id_ = new_id;
            model_loaded_ = false; // require re-init
        }
    } else if (name == USE_DETECT_META_KEY) {
        use_detect_meta_ = value.Get<bool>();
    } else {
        return false;
    }
    return true;
}

PropertyValue ClassifierLynxiProcessor::GetProperty(const std::string& name) const {
    if (name == MODEL_PATH_KEY) return PropertyValue(model_path_);
    if (name == LABELS_FILE_KEY) return PropertyValue(labels_file_);
    if (name == INPUT_SIZE_KEY) return PropertyValue(input_size_);
    if (name == PREPROCESS_TYPE_KEY) return PropertyValue(static_cast<int>(pre_process_type_));
    if (name == DEVICE_ID_KEY) return PropertyValue(static_cast<int>(device_id_));
    if (name == USE_DETECT_META_KEY) return PropertyValue(use_detect_meta_);
    return PropertyValue("");
}

void ClassifierLynxiProcessor::ImageFileClassification(std::string image_file_path, const uint8_t class_id) {
    // This method can be used for file-based classification if needed
    // For now, it's a placeholder as the main classification happens in ProcessFrame
    GST_DEBUG("ImageFileClassification called for: %s, class_id: %d", image_file_path.c_str(), class_id);
}

std::vector<cv::Rect> ClassifierLynxiProcessor::BuildRoisFromMeta(GstBuffer* buffer, int img_w, int img_h) {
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

} // namespace msf

