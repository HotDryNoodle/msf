/* MSF YOLOv8 Processor Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "yolov8_mps_processor.hpp"
#include <gst/gst.h>
#include <glib.h>
#include <algorithm>
#include <cstring>
#include <iostream>
#include <random>

// 使用增强版宏生成专属 GStreamer 元素类型和属性支持
DEFINE_GST_ALGORITHM_ELEMENT_WITH_PROPERTIES(
                                            msf::Yolov8Processor,
                                            "Yolov8Detection",        // 算法类型名
                                            Yolov8Detection,          // GStreamer元素类名
                                            yolov8_detection,         // 小写元素名
                                            YOLOV8_DETECTION,         // 大写元素名
                                            "YOLOv8 Object Detection", // 显示名称
                                            "Filter/Video/Detector",  // 分类
                                            "YOLOv8 object detection with MPS acceleration", // 描述
                                            "MSF Project");           // 作者

namespace msf {

#define MODEL_PATH_KEY      "model-path"
#define INPUT_SIZE_KEY      "input-size"
#define CONFIG_THRESHOLD_KEY    "confidence-threshold"
#define NMS_THRESHOLD_KEY    "nms-threshold"
#define USE_MPS_KEY          "use-mps"
#define DARW_DETECTIOSN_KEY  "draw-detections"

Yolov8Processor::Yolov8Processor()
    : model_path_("../../data/yolov8n_mps.torchscript"),
      input_size_(640),
      conf_threshold_(0.25f),
      nms_threshold_(0.45f),
      use_mps_(true),
      draw_detections_(true),
      detected_objects_(0),
      processed_frames_(0),
      device_(at::kMPS) {
    
    // Initialize video info structures
    gst_video_info_init(&input_info_);
    gst_video_info_init(&output_info_);
    
    // Initialize default COCO class names
    class_names_ = GetCocoClassNames();
}

GstFlowReturn Yolov8Processor::ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) {
    
    // Get frame information
    GstVideoFormat format = GST_VIDEO_FRAME_FORMAT(&in_frame);
    int width = GST_VIDEO_FRAME_WIDTH(&in_frame);
    int height = GST_VIDEO_FRAME_HEIGHT(&in_frame);
    
    GST_DEBUG("Processing frame: %dx%d, format=%s", 
              width, height, gst_video_format_to_string(format));
    
    try {
        // Convert GstVideoFrame to OpenCV Mat (read from in_frame)
        cv::Mat input_image = ConvertGstFrameToMat(in_frame);
        cv::Mat processed_image = input_image.clone();
        
        // Preprocess image for YOLOv8
        at::Tensor input_tensor = PreprocessImage(input_image);
        
        // Model inference
        std::vector<torch::jit::IValue> inputs;
        inputs.emplace_back(input_tensor);
        
        at::Tensor output;
        {
            at::NoGradGuard no_grad;
            output = module_.forward(inputs).toTensor();
        }
        
        // Postprocess and get detections
        cv::Size original_size(width, height);
        std::vector<Detection> detections = PostprocessOutput(output, original_size);
        
        // Update statistics
        detected_objects_ += detections.size();
        processed_frames_++;
        
        GST_DEBUG("YOLOv8 detected %zu objects in frame %llu",
                  detections.size(), 
                  static_cast<unsigned long long>(processed_frames_));
        
        // Draw detection results if enabled
        if (draw_detections_ && !detections.empty()) {
            DrawDetectionResults(processed_image, detections);
        }
        
        // Convert processed image to output frame
        ConvertMatToGstFrame(processed_image, out_frame);
        
    } catch (const std::exception& e) {
        // Handle MPS device fallback
        if (device_.type() == at::kMPS && 
            std::string(e.what()).find("mps") != std::string::npos) {
            GST_WARNING("MPS device error, falling back to CPU: %s", e.what());
            device_ = at::Device(at::kCPU);
            module_.to(device_);
            return ProcessFrame(in_frame, out_frame); // Retry with CPU
        }
        
        GST_ERROR("YOLOv8 processing failed: %s", e.what());
        return GST_FLOW_ERROR;
    }
    
    return GST_FLOW_OK;
}

GstFlowReturn Yolov8Processor::ProcessFrameIp(GstVideoFrame& frame) {
    // Get frame information
    GstVideoFormat format = GST_VIDEO_FRAME_FORMAT(&frame);
    int width = GST_VIDEO_FRAME_WIDTH(&frame);
    int height = GST_VIDEO_FRAME_HEIGHT(&frame);
    
    GST_DEBUG("Processing frame in-place: %dx%d, format=%s", 
              width, height, gst_video_format_to_string(format));
    
    try {
        // Convert GstVideoFrame to OpenCV Mat (read-only, no modification needed)
        cv::Mat input_image = ConvertGstFrameToMat(frame);
        
        // Preprocess image for YOLOv8
        at::Tensor input_tensor = PreprocessImage(input_image);
        
        // Model inference
        std::vector<torch::jit::IValue> inputs;
        inputs.emplace_back(input_tensor);
        
        at::Tensor output;
        {
            at::NoGradGuard no_grad;
            output = module_.forward(inputs).toTensor();
        }
        
        // Postprocess and get detections
        cv::Size original_size(width, height);
        std::vector<Detection> detections = PostprocessOutput(output, original_size);
        
        // Update statistics
        detected_objects_ += detections.size();
        processed_frames_++;
        
        GST_DEBUG("YOLOv8 detected %zu objects in frame %llu",
                  detections.size(), 
                  static_cast<unsigned long long>(processed_frames_));
        
        // Note: In in-place mode, we don't draw detections (draw_detections_ must be false)
        // Image data is not modified, so no need to write back
        // The frame buffer already contains the original image data
        
        // TODO: Add detection meta if needed (similar to ClassificationMeta)
        // For now, we just do detection without modifying the image
        
    } catch (const std::exception& e) {
        // Handle MPS device fallback
        if (device_.type() == at::kMPS && 
            std::string(e.what()).find("mps") != std::string::npos) {
            GST_WARNING("MPS device error, falling back to CPU: %s", e.what());
            device_ = at::Device(at::kCPU);
            module_.to(device_);
            return ProcessFrameIp(frame); // Retry with CPU
        }
        
        GST_ERROR("YOLOv8 processing failed: %s", e.what());
        return GST_FLOW_ERROR;
    }
    
    return GST_FLOW_OK;
}

bool Yolov8Processor::SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) {
    // Copy input/output info
    input_info_ = in_info;
    output_info_ = out_info;
    
    GST_DEBUG("Video info configured: %dx%d, format=%s",
              GST_VIDEO_INFO_WIDTH(&input_info_),
              GST_VIDEO_INFO_HEIGHT(&input_info_),
              gst_video_format_to_string(GST_VIDEO_INFO_FORMAT(&input_info_)));
    
    return true;
}

bool Yolov8Processor::InitializeModel() {
    try {
        // Load TorchScript model
        module_ = torch::jit::load(model_path_);
        module_.eval();
        
        // Set device
        if (use_mps_) {
            try {
                // Test MPS device availability
                at::Device mps_device(at::kMPS);
                at::Tensor test_tensor = at::rand({2, 2}, mps_device);
                device_ = mps_device;
                GST_WARNING("✅ Using MPS device for inference");
            } catch (const std::exception& e) {
                device_ = at::Device(at::kCPU);
                GST_WARNING("⚠️ MPS not available, using CPU device: %s", e.what());
            }
        } else {
            device_ = at::Device(at::kCPU);
            GST_WARNING("🔄 Using CPU device for inference");
        }
        
        // Move model to device
        module_.to(device_);
        
        GST_INFO("✅ YOLOv8 model initialized successfully");
        GST_INFO("   Model path: %s", model_path_.c_str());
        GST_INFO("   Input size: %dx%d", input_size_, input_size_);
        GST_INFO("   Confidence threshold: %.3f", conf_threshold_);
        GST_INFO("   NMS threshold: %.3f", nms_threshold_);
        
        return true;
        
    } catch (const std::exception& e) {
        GST_ERROR("Failed to initialize YOLOv8 model: %s", e.what());
        return false;
    }
}

cv::Mat Yolov8Processor::ConvertGstFrameToMat(GstVideoFrame& frame) {
    GstVideoFormat format = GST_VIDEO_FRAME_FORMAT(&frame);
    int width = GST_VIDEO_FRAME_WIDTH(&frame);
    int height = GST_VIDEO_FRAME_HEIGHT(&frame);
    
    cv::Mat result;
    
    switch (format) {
        case GST_VIDEO_FORMAT_RGB: {
            cv::Mat rgb_mat(height, width, CV_8UC3, GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                           GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
            cv::cvtColor(rgb_mat, result, cv::COLOR_RGB2BGR);
            break;
        }
        case GST_VIDEO_FORMAT_BGR: {
            result = cv::Mat(height, width, CV_8UC3, GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                            GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0)).clone();
            break;
        }
        default:
            GST_ERROR("Unsupported video format for YOLOv8: %s",
                      gst_video_format_to_string(format));
            result = cv::Mat::zeros(height, width, CV_8UC3);
            break;
    }
    
    return result;
}

void Yolov8Processor::ConvertMatToGstFrame(const cv::Mat& mat, GstVideoFrame& frame) {
    GstVideoFormat format = GST_VIDEO_FRAME_FORMAT(&frame);
    int width = GST_VIDEO_FRAME_WIDTH(&frame);
    int height = GST_VIDEO_FRAME_HEIGHT(&frame);
    
    if (mat.cols != width || mat.rows != height) {
        GST_WARNING("Mat size mismatch: expected %dx%d, got %dx%d",
                    width, height, mat.cols, mat.rows);
        return;
    }
    
    switch (format) {
        case GST_VIDEO_FORMAT_RGB: {
            cv::Mat rgb_mat;
            cv::cvtColor(mat, rgb_mat, cv::COLOR_BGR2RGB);
            cv::Mat dst(height, width, CV_8UC3, GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                       GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
            rgb_mat.copyTo(dst);
            break;
        }
        case GST_VIDEO_FORMAT_BGR: {
            cv::Mat dst(height, width, CV_8UC3, GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                       GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
            mat.copyTo(dst);
            break;
        }
        default:
            GST_WARNING("Unsupported video format for conversion: %s",
                        gst_video_format_to_string(format));
            break;
    }
}

at::Tensor Yolov8Processor::PreprocessImage(const cv::Mat& image) {
    cv::Mat processed_image;
    
    // Resize with aspect ratio preservation
    cv::Mat resized_image;
    float scale = std::min(static_cast<float>(input_size_) / image.cols,
                          static_cast<float>(input_size_) / image.rows);
    
    int new_width = static_cast<int>(image.cols * scale);
    int new_height = static_cast<int>(image.rows * scale);
    
    cv::resize(image, resized_image, cv::Size(new_width, new_height));
    
    // Create padded image
    cv::Mat padded_image = cv::Mat::zeros(input_size_, input_size_, CV_8UC3);
    int pad_x = (input_size_ - new_width) / 2;
    int pad_y = (input_size_ - new_height) / 2;
    
    resized_image.copyTo(padded_image(cv::Rect(pad_x, pad_y, new_width, new_height)));
    
    // Convert BGR to RGB
    cv::cvtColor(padded_image, processed_image, cv::COLOR_BGR2RGB);
    
    // Convert to float and normalize
    processed_image.convertTo(processed_image, CV_32F, 1.0 / 255.0);
    
    // Convert to tensor (HWC -> CHW)
    at::Tensor tensor = at::from_blob(processed_image.data, 
                                        {input_size_, input_size_, 3}, 
                                        at::kFloat);
    tensor = tensor.permute({2, 0, 1}); // HWC -> CHW
    tensor = tensor.unsqueeze(0);       // Add batch dimension
    
    // Move to device
    tensor = tensor.to(device_);
    
    return tensor;
}

std::vector<Detection> Yolov8Processor::PostprocessOutput(const at::Tensor& output,
                                                          const cv::Size& original_size) {
    // Move output to CPU for processing
    at::Tensor cpu_output = output.to(at::kCPU);
    
    // YOLOv8 output format: [batch_size, 84, 8400]
    auto output_accessor = cpu_output.accessor<float, 3>();
    
    std::vector<Detection> raw_detections;
    
    int num_detections = cpu_output.size(2); // 8400
    int num_classes = cpu_output.size(1) - 4; // 80 (COCO)
    
    for (int i = 0; i < num_detections; ++i) {
        // Get bounding box coordinates
        float center_x = output_accessor[0][0][i];
        float center_y = output_accessor[0][1][i];
        float width = output_accessor[0][2][i];
        float height = output_accessor[0][3][i];
        
        // Find highest confidence class
        float max_conf = 0.0f;
        int class_id = -1;
        
        for (int j = 0; j < num_classes; ++j) {
            float conf = output_accessor[0][4 + j][i];
            if (conf > max_conf) {
                max_conf = conf;
                class_id = j;
            }
        }
        
        // Filter low confidence detections
        if (max_conf >= conf_threshold_) {
            // Convert bbox format: center -> top-left corner
            float x = center_x - width / 2.0f;
            float y = center_y - height / 2.0f;
            
            // Scale to original image size
            float scale = std::min(static_cast<float>(input_size_) / original_size.width,
                                  static_cast<float>(input_size_) / original_size.height);
            
            float pad_x = (input_size_ - original_size.width * scale) / 2.0f;
            float pad_y = (input_size_ - original_size.height * scale) / 2.0f;
            
            // Adjust coordinates
            x = (x - pad_x) / scale;
            y = (y - pad_y) / scale;
            width = width / scale;
            height = height / scale;
            
            // Clamp to image bounds
            x = std::max(0.0f, std::min(x, static_cast<float>(original_size.width)));
            y = std::max(0.0f, std::min(y, static_cast<float>(original_size.height)));
            width = std::min(width, static_cast<float>(original_size.width) - x);
            height = std::min(height, static_cast<float>(original_size.height) - y);
            
            cv::Rect2f bbox(x, y, width, height);
            std::string class_name = (class_id < static_cast<int>(class_names_.size()))
                                    ? class_names_[class_id]
                                    : "unknown";
            
            raw_detections.emplace_back(bbox, max_conf, class_id, class_name);
        }
    }
    
    // Apply NMS
    ApplyNms(raw_detections);
    
    return raw_detections;
}

void Yolov8Processor::ApplyNms(std::vector<Detection>& detections) {
    // Sort by confidence descending
    std::sort(detections.begin(), detections.end(),
              [](const Detection& a, const Detection& b) {
                  return a.confidence > b.confidence;
              });
    
    std::vector<bool> suppressed(detections.size(), false);
    
    for (size_t i = 0; i < detections.size(); ++i) {
        if (suppressed[i]) continue;
        
        for (size_t j = i + 1; j < detections.size(); ++j) {
            if (suppressed[j]) continue;
            
            // Only apply NMS to same class
            if (detections[i].class_id != detections[j].class_id) continue;
            
            float iou = CalculateIou(detections[i].bbox, detections[j].bbox);
            if (iou > nms_threshold_) {
                suppressed[j] = true;
            }
        }
    }
    
    // Remove suppressed detections
    detections.erase(
        std::remove_if(detections.begin(), detections.end(),
                      [&suppressed, &detections](const Detection& detection) {
                          size_t index = &detection - &detections[0];
                          return suppressed[index];
                      }),
        detections.end());
}

void Yolov8Processor::DrawDetectionResults(cv::Mat& image, 
                                          const std::vector<Detection>& detections) {
    // Generate random colors for classes
    static std::vector<cv::Scalar> colors;
    if (colors.empty()) {
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_int_distribution<> dis(0, 255);
        
        for (int i = 0; i < 80; ++i) {
            colors.emplace_back(dis(gen), dis(gen), dis(gen));
        }
    }
    
    for (const auto& detection : detections) {
        cv::Scalar color = (detection.class_id < static_cast<int>(colors.size()))
                          ? colors[detection.class_id]
                          : cv::Scalar(0, 255, 0);
        
        // Draw bounding box
        cv::rectangle(image, detection.bbox, color, 2);
        
        // Draw label
        std::string label = detection.class_name + " " +
                           std::to_string(static_cast<int>(detection.confidence * 100)) + "%";
        
        int baseline = 0;
        cv::Size label_size = cv::getTextSize(label, cv::FONT_HERSHEY_SIMPLEX, 0.5, 1, &baseline);
        
        cv::Point label_origin(detection.bbox.x, detection.bbox.y - label_size.height);
        
        // Draw label background
        cv::rectangle(image,
                     cv::Point(label_origin.x, label_origin.y - baseline),
                     cv::Point(label_origin.x + label_size.width,
                              label_origin.y + label_size.height),
                     color, cv::FILLED);
        
        // Draw label text
        cv::putText(image, label, label_origin, cv::FONT_HERSHEY_SIMPLEX, 0.5,
                   cv::Scalar(255, 255, 255), 1);
    }
}

float Yolov8Processor::CalculateIou(const cv::Rect2f& box1, const cv::Rect2f& box2) {
    float x1 = std::max(box1.x, box2.x);
    float y1 = std::max(box1.y, box2.y);
    float x2 = std::min(box1.x + box1.width, box2.x + box2.width);
    float y2 = std::min(box1.y + box1.height, box2.y + box2.height);
    
    if (x2 <= x1 || y2 <= y1) return 0.0f;
    
    float intersection = (x2 - x1) * (y2 - y1);
    float union_area = box1.area() + box2.area() - intersection;
    
    return union_area > 0 ? intersection / union_area : 0.0f;
}

void Yolov8Processor::ResetStatistics() {
    detected_objects_ = 0;
    processed_frames_ = 0;
}

std::vector<std::string> Yolov8Processor::GetCocoClassNames() {
    return {
        "person", "bicycle", "car", "motorcycle", "airplane", "bus", "train", "truck",
        "boat", "traffic light", "fire hydrant", "stop sign", "parking meter", "bench",
        "bird", "cat", "dog", "horse", "sheep", "cow", "elephant", "bear", "zebra",
        "giraffe", "backpack", "umbrella", "handbag", "tie", "suitcase", "frisbee",
        "skis", "snowboard", "sports ball", "kite", "baseball bat", "baseball glove",
        "skateboard", "surfboard", "tennis racket", "bottle", "wine glass", "cup",
        "fork", "knife", "spoon", "bowl", "banana", "apple", "sandwich", "orange",
        "broccoli", "carrot", "hot dog", "pizza", "donut", "cake", "chair", "couch",
        "potted plant", "bed", "dining table", "toilet", "tv", "laptop", "mouse",
        "remote", "keyboard", "cell phone", "microwave", "oven", "toaster", "sink",
        "refrigerator", "book", "clock", "vase", "scissors", "teddy bear", "hair drier",
        "toothbrush"
    };
}

//==============================================================================
// Property Management Interface Implementation
//==============================================================================

PropertyDefinitions Yolov8Processor::GetPropertyDefinitions() const {
    PropertyDefinitions definitions;
    
    // Model path property
    PropertyDefinition model_path_def(MODEL_PATH_KEY, PROPERTY_TYPE_STRING, 
                                        PropertyValue("data/yolov8n_mps.torchscript"),
                                        "Path to YOLOv8 TorchScript model file");
    definitions.emplace_back(model_path_def);
    
    // Input size property
    PropertyDefinition input_size_def(INPUT_SIZE_KEY, PROPERTY_TYPE_INTEGER, 
                                     PropertyValue(640),
                                     "Model input size (width and height)");
    input_size_def.min_value = Optional<PropertyValue>(PropertyValue(320));
    input_size_def.max_value = Optional<PropertyValue>(PropertyValue(1280));
    definitions.emplace_back(input_size_def);

    // Confidence threshold property
    PropertyDefinition conf_threshold_def(CONFIG_THRESHOLD_KEY, PROPERTY_TYPE_FLOAT, 
                                         PropertyValue(0.25f),
                                         "Object detection confidence threshold");
    conf_threshold_def.min_value = Optional<PropertyValue>(PropertyValue(0.0f));
    conf_threshold_def.max_value = Optional<PropertyValue>(PropertyValue(1.0f));
    definitions.emplace_back(conf_threshold_def);
    
    // NMS threshold property
    PropertyDefinition nms_threshold_def(NMS_THRESHOLD_KEY, PROPERTY_TYPE_FLOAT, 
                                        PropertyValue(0.45f),
                                        "Non-maximum suppression threshold");
    nms_threshold_def.min_value = Optional<PropertyValue>(PropertyValue(0.0f));
    nms_threshold_def.max_value = Optional<PropertyValue>(PropertyValue(1.0f));
    definitions.emplace_back(nms_threshold_def);
    
    // Use MPS property
    PropertyDefinition use_mps_def(USE_MPS_KEY, PROPERTY_TYPE_BOOLEAN, 
                                  PropertyValue(true),
                                  "Use Metal Performance Shaders (MPS) acceleration");
    definitions.emplace_back(use_mps_def);
    
    // Draw detections property
    PropertyDefinition draw_detections_def(DARW_DETECTIOSN_KEY, PROPERTY_TYPE_BOOLEAN, 
                                          PropertyValue(true),
                                          "Draw detection results on output frames");
    definitions.emplace_back(draw_detections_def);
    
    return definitions;
}

bool Yolov8Processor::SetProperty(const std::string& name, const PropertyValue& value) { 
    auto defines = GetPropertyDefinitions();
    auto it = std::find_if(defines.begin(), defines.end(), [&name](PropertyDefinition& m){
        if( m.name == name )  return true;
        return false;
    });
    if(it != defines.end() && it->ValidateValue(value)){
        bool needs_reconfiguration = false;
        
        if (name == MODEL_PATH_KEY) {
            model_path_ = value.Get<std::string>();
            needs_reconfiguration = true;
        } else if (name == INPUT_SIZE_KEY) {
            input_size_ = value.Get<int>();
            needs_reconfiguration = true;
        } else if (name == CONFIG_THRESHOLD_KEY) {
            conf_threshold_ = value.Get<float>();
        } else if (name == NMS_THRESHOLD_KEY) {
            nms_threshold_ = value.Get<float>();
        } else if (name == USE_MPS_KEY) {
            use_mps_ = value.Get<bool>();
            needs_reconfiguration = true;
        } else if (name == DARW_DETECTIOSN_KEY) {
            draw_detections_ = value.Get<bool>();
        } else {
            return false;
        }
        
        // Reconfigure if needed
        if (needs_reconfiguration) {
            // Try to reconfigure if we have enough information
            if (!model_path_.empty()) {
                InitializeModel();
            }
        }
        return true;
    }
    else{
        GST_WARNING("SetProperty err: can't find name or value is invaild!");
        return false;
    }
}

PropertyValue Yolov8Processor::GetProperty(const std::string& name) const {
    if (name == MODEL_PATH_KEY) {
        return PropertyValue(model_path_);
    } else if (name == INPUT_SIZE_KEY) {
        return PropertyValue(input_size_);
    } else if (name == CONFIG_THRESHOLD_KEY) {
        return PropertyValue(conf_threshold_);
    } else if (name == NMS_THRESHOLD_KEY) {
        return PropertyValue(nms_threshold_);
    } else if (name == USE_MPS_KEY) {
        return PropertyValue(use_mps_);
    } else if (name == DARW_DETECTIOSN_KEY) {
        return PropertyValue(draw_detections_);
    }
    
    // Return default string value for unknown properties
    return PropertyValue(std::string(""));
}

} // namespace msf
