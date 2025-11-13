/* MSF DeepSort Processor Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "deepsort_lynxi_processor.hpp"
#include <gst/gst.h>
#include <glib.h>
#include <algorithm>
#include <cstring>
#include <iostream>
#include <random>
#include <ctime>

// Lynxi detection post-processing
#include "detect.h"
#include "typeConv.h"
#include "yolovXPostProcess.h"

#include "unit.hpp"

// Register GStreamer element with property support
DEFINE_GST_ALGORITHM_ELEMENT_WITH_PROPERTIES(
                                            msf::DeepsortProcessor,
                                            "deepsorttracking",
                                            DeepsortTracking,
                                            deepsort_tracking,
                                            DEEPSORT_TRACKING,
                                            "DeepSort Object Tracking",
                                            "Filter/Video/Tracker",
                                            "DeepSort multi-object tracking with MPS acceleration",
                                            "MSF Project");

namespace msf {

// Property keys
#define DETECT_MODEL_PATH_KEY   "detect-model-path"
#define FEATURE_MODEL_PATH_KEY  "feature-model-path"
#define INPUT_SIZE_KEY          "input-size"
#define CONFIDENCE_THRESHOLD_KEY "confidence-threshold"
#define NMS_THRESHOLD_KEY       "nms-threshold"
#define MAX_COSINE_DISTANCE_KEY "max-cosine-distance"
#define NN_BUDGET_KEY           "nn-budget"
#define MAX_AGE_KEY             "max-age"
#define DRAW_TRACKS_KEY         "draw-tracks"

const uint32_t MAX_BATCH = 20;
DeepsortProcessor::DeepsortProcessor()
    : detect_model_path_("../../data/Net_V8_ONNX"),
      feature_model_path_("../../data/Net_REID"),
      input_size_(640),
      feature_height_(256),
      feature_width_(128),
      conf_threshold_(0.5f),
      nms_threshold_(0.45f),
      max_cosine_distance_(0.2f),
      nn_budget_(100),
      max_age_(30),
      n_init_(3),
      draw_tracks_(true),
      tracked_objects_(0),
      processed_frames_(0),
      tracker_id_(std::time(nullptr)),
      models_initialized_(false),
      device_id_(0),
      send_stream_detect_(nullptr),
      recv_stream_detect_(nullptr),
      send_stream_feature_(nullptr),
      recv_stream_feature_(nullptr) {
    
    // Initialize video info structures
    gst_video_info_init(&input_info_);
    gst_video_info_init(&output_info_);
    
    // Initialize COCO class names
    class_names_ = GetCocoClassNames();
    
    // Create DeepSort tracker
    tracker_ = std::make_unique<tracker>(max_cosine_distance_, nn_budget_, 
                                        0.7f, max_age_, n_init_);
    
    GST_INFO("DeepSort processor created with tracker ID: %lld", 
             static_cast<long long>(tracker_id_));
}

DeepsortProcessor::~DeepsortProcessor() {
    GST_INFO("DeepSort processor destroyed, processed %llu frames, tracked %llu objects",
             static_cast<unsigned long long>(processed_frames_),
             static_cast<unsigned long long>(tracked_objects_));
    
    // Clean up lynxi resources
    if (models_initialized_) {
        Environment::GetInstance()->setContext(device_id_);
        
        // Wait and close all streams
        if (send_stream_detect_) {
            send_stream_detect_->wait_and_close();
            delete send_stream_detect_;
            send_stream_detect_ = nullptr;
        }
        if (recv_stream_detect_) {
            recv_stream_detect_->wait_and_close();
            delete recv_stream_detect_;
            recv_stream_detect_ = nullptr;
        }
        if (send_stream_feature_) {
            send_stream_feature_->wait_and_close();
            delete send_stream_feature_;
            send_stream_feature_ = nullptr;
        }
        if (recv_stream_feature_) {
            recv_stream_feature_->wait_and_close();
            delete recv_stream_feature_;
            recv_stream_feature_ = nullptr;
        }
        
        // Delete models
        if (model_detect_) {
            delete model_detect_;
            model_detect_ = nullptr;
        }
        if (model_feature_) {
            delete model_feature_;
            model_feature_ = nullptr;
        }
        
        // Destroy context
        Environment::GetInstance()->destroyContext(device_id_);
    }
}

GstFlowReturn DeepsortProcessor::ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) {
    // Initialize models on first frame
    if (!models_initialized_) {
        if (!InitializeModels()) {
            GST_ERROR("Failed to initialize models");
            return GST_FLOW_ERROR;
        }
        models_initialized_ = true;
    }
    
    // Get frame information
    GstVideoFormat format = GST_VIDEO_FRAME_FORMAT(&in_frame);
    int width = GST_VIDEO_FRAME_WIDTH(&in_frame);
    int height = GST_VIDEO_FRAME_HEIGHT(&in_frame);
    
    GST_DEBUG("Processing frame: %dx%d, format=%s", 
              width, height, gst_video_format_to_string(format));
    
    try {
        // 1. Convert GstVideoFrame to OpenCV Mat (read from in_frame)
        cv::Mat input_image = util::ConvertGstFrameToMat(in_frame);
        cv::Mat processed_image(input_image.size(), CV_8UC3, GST_VIDEO_FRAME_PLANE_DATA(&out_frame, 0),
                       GST_VIDEO_FRAME_PLANE_STRIDE(&out_frame, 0));
        input_image.copyTo(processed_image);
        
        // 2. Stage 1: YOLOv8 Object Detection
        std::vector<Detection> detections = RunDetection(input_image);
        
        GST_DEBUG("Detected %zu objects", detections.size());
        
        // 3. Stage 2: Feature Extraction and Conversion
        DETECTIONS deepsort_detections = ExtractFeaturesAndConvert(input_image, detections);
        
        // 4. Stage 3: DeepSort Tracking
        std::vector<TrackingResult> tracks = RunTracking(deepsort_detections);
        
        GST_DEBUG("Tracking %zu objects", tracks.size());
        
        // Update statistics
        processed_frames_++;
        tracked_objects_ += tracks.size();
        
        // 5. Draw tracking results (ID + bbox)
        if (draw_tracks_ && !tracks.empty()) {
            DrawTrackingResults(processed_image, tracks);
        }
        
    } catch (const std::exception& e) {

        GST_ERROR("DeepSort processing failed: %s", e.what());
        return GST_FLOW_ERROR;
    }
    
    return GST_FLOW_OK;
}

void DeepsortProcessor::UpdateMeta(RsImageMeta& meta) {
    // Update basic metadata
    meta.width = GST_VIDEO_INFO_WIDTH(&output_info_);
    meta.height = GST_VIDEO_INFO_HEIGHT(&output_info_);
    meta.format = GST_VIDEO_INFO_FORMAT(&output_info_);
    meta.acquisition_time = gst_util_get_timestamp();
    
    // Add algorithm-specific metadata
    meta.sensor_name = "DeepSortTracking";
    meta.pixel_depth = (GST_VIDEO_INFO_FORMAT(&output_info_) == GST_VIDEO_FORMAT_GRAY16_LE) ? 16 : 8;
    meta.band_count = GST_VIDEO_INFO_N_COMPONENTS(&output_info_);
    
    GST_DEBUG("Updated metadata for DeepSort processor, frame %llu, objects tracked: %llu",
              static_cast<unsigned long long>(processed_frames_),
              static_cast<unsigned long long>(tracked_objects_));
}

bool DeepsortProcessor::SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) {
    // Copy input/output info
    input_info_ = in_info;
    output_info_ = out_info;
    
    GST_DEBUG("Video info configured: %dx%d, format=%s",
              GST_VIDEO_INFO_WIDTH(&input_info_),
              GST_VIDEO_INFO_HEIGHT(&input_info_),
              gst_video_format_to_string(GST_VIDEO_INFO_FORMAT(&input_info_)));
    
    return true;
}

bool DeepsortProcessor::InitializeModels() {
    try {
        GST_INFO("Initializing DeepSort models with Lynxi acceleration...");
        
        // 1. Create Lynxi context
        GST_INFO("Creating Lynxi context for device %d", device_id_);
        Environment::GetInstance()->createContext(
            device_id_,
            [this](lynStream_t stream, ErrorMsg&& msg) {
                GST_ERROR("Lynxi stream{ptr:%p} error on device %d: %s (module: %s, code: %d, function: %s)",
                         stream , device_id_, 
                         msg.err_msg.c_str(), msg.err_module.c_str(), msg.err_code, msg.err_function.c_str());
            });
        Environment::GetInstance()->setContext(device_id_);
        
        // 2. Load YOLOv8 detection model
        GST_INFO("Loading detection model: %s", detect_model_path_.c_str());
        model_detect_ = new lynsdk::Model(detect_model_path_);
        auto detect_desc = model_detect_->get_model_desc();
        GST_INFO("Detection model loaded: input=%zux%zu, batch=%zu",
                 static_cast<size_t>(detect_desc.input[0].dims[2]),
                 static_cast<size_t>(detect_desc.input[0].dims[1]),
                 static_cast<size_t>(model_detect_->get_batch_size()));
        
        // Update input_size from model
        if (detect_desc.input.size() > 0 && detect_desc.input[0].dims.size() >= 3) {
            input_size_ = detect_desc.input[0].dims[2];
        }
        
        // 3. Load ReID feature extraction model
        GST_INFO("Loading feature extraction model: %s", feature_model_path_.c_str());
        model_feature_ = new lynsdk::Model(feature_model_path_);
        auto feature_desc = model_feature_->get_model_desc();
        GST_INFO("Feature model loaded: input=%zux%zu, batch=%zu",
                 static_cast<size_t>(feature_desc.input[0].dims[2]),
                 static_cast<size_t>(feature_desc.input[0].dims[1]),
                 static_cast<size_t>(model_feature_->get_batch_size()));
        
        // Update feature size from model
        if (feature_desc.input.size() > 0 && feature_desc.input[0].dims.size() >= 3) {
            feature_width_ = feature_desc.input[0].dims[2];
            feature_height_ = feature_desc.input[0].dims[1];
        }
        
        // 4. Create inference streams
        GST_INFO("Creating inference streams...");
        send_stream_detect_ = new lynsdk::Stream();
        recv_stream_detect_ = new lynsdk::Stream();
        send_stream_feature_ = new lynsdk::Stream();
        recv_stream_feature_ = new lynsdk::Stream();
        
        GST_INFO("✅ DeepSort models initialized successfully");
        GST_INFO("   Detection model: %s", detect_model_path_.c_str());
        GST_INFO("   Feature model: %s", feature_model_path_.c_str());
        GST_INFO("   Input size: %dx%d", input_size_, input_size_);
        GST_INFO("   Feature size: %dx%d", feature_width_, feature_height_);
        GST_INFO("   Confidence threshold: %.3f", conf_threshold_);
        GST_INFO("   Max cosine distance: %.3f", max_cosine_distance_);
        
        return true;
        
    } catch (const std::exception& e) {
        GST_ERROR("Failed to initialize DeepSort models: %s", e.what());
        return false;
    }
}

std::vector<Detection> DeepsortProcessor::RunDetection(const cv::Mat& image) {
    Environment::GetInstance()->setContext(device_id_);
    
    // 1. Preprocess image for YOLOv8
    lynsdk::LynData input_data(model_detect_->get_inputs_size(), 1);
    PreprocessForDetection(image, input_data);
    
    // 2. Model inference
    lynsdk::LynData output_data(model_detect_->get_outputs_size(), 1);
    model_detect_->predict(*send_stream_detect_, *recv_stream_detect_, input_data, output_data);
    send_stream_detect_->wait();
    recv_stream_detect_->wait();
    
    // 3. Postprocess and get detections
    cv::Size original_size(image.cols, image.rows);
    std::vector<Detection> detections = PostprocessDetection(output_data, original_size);
    
    return detections;
}

DETECTIONS DeepsortProcessor::ExtractFeaturesAndConvert(const cv::Mat& image,
                                                        const std::vector<Detection>& detections) {
    DETECTIONS deepsort_detections;
    
    if (detections.empty()) {
        return deepsort_detections;
    }
    // Extract features for all detections
    std::vector<FEATURE> features = ExtractFeatures(image, detections);
    // Convert to DETECTION_ROW format
    deepsort_detections.resize(detections.size());
    for (size_t i = 0; i < detections.size(); ++i) {
        const auto& det = detections[i];
        auto& ds_det = deepsort_detections[i];
        
        // Convert bbox format: (x, y, w, h) -> tlwh
        ds_det.tlwh[0] = det.bbox.x;
        ds_det.tlwh[1] = det.bbox.y;
        ds_det.tlwh[2] = det.bbox.width;
        ds_det.tlwh[3] = det.bbox.height;
        
        ds_det.confidence = det.confidence;
        ds_det.class_label = det.class_id;
        ds_det.feature = features[i];
    }
    
    return deepsort_detections;
}

std::vector<TrackingResult> DeepsortProcessor::RunTracking(const DETECTIONS& detections) {
    std::vector<TrackingResult> results;
    
    if (!tracker_) {
        GST_WARNING("Tracker not initialized");
        return results;
    }
    
    // DeepSort predict and update
    tracker_->predict();
    tracker_->update(detections);
    
    // Extract confirmed tracks (note: not using const reference because Track methods are not const)
    for (auto& track : tracker_->tracks) {
        if (track.is_confirmed() && track.time_since_update <= 1) {
            auto box = track.to_tlwh();
            
            cv::Rect2f bbox(box[0], box[1], box[2], box[3]);
            
            // Find corresponding detection for class info
            int class_id = 0;  // Default to person
            std::string class_name = "object";
            float confidence = 0.0f;
            
            // Try to match with input detections
            if (!detections.empty()) {
                // Use the class from the most recent detection
                // In a real scenario, you might want to maintain class history
                class_id = detections[0].class_label;
                class_name = (class_id < static_cast<int>(class_names_.size())) 
                            ? class_names_[class_id] : "object";
                confidence = detections[0].confidence;
            }
            
            results.emplace_back(track.track_id, bbox, confidence, class_id, class_name);
        }
    }
    
    return results;
}

//==============================================================================
// Helper Methods - Detection (YOLOv8)
//==============================================================================

void DeepsortProcessor::PreprocessForDetection(const cv::Mat& image, lynsdk::LynData& input_data) {
    // Resize with aspect ratio preservation (letterbox)
    float scale = std::min(static_cast<float>(input_size_) / image.cols,
                          static_cast<float>(input_size_) / image.rows);
    
    int new_width = static_cast<int>(image.cols * scale);
    int new_height = static_cast<int>(image.rows * scale);
    
    cv::Mat resized_image;
    cv::resize(image, resized_image, cv::Size(new_width, new_height));
    
    // Create padded image (letterbox padding)
    cv::Mat padded_image = cv::Mat::zeros(input_size_, input_size_, CV_8UC3);
    int pad_x = (input_size_ - new_width) / 2;
    int pad_y = (input_size_ - new_height) / 2;
    
    resized_image.copyTo(padded_image(cv::Rect(pad_x, pad_y, new_width, new_height)));
    
    // Copy data to Lynxi device memory
    // Lynxi expects data in HWC format (height, width, channels)
    size_t image_size = input_size_ * input_size_ * 3;
    lynMemcpy(input_data.pointer(), padded_image.ptr(), image_size, ClientToServer);
    
    GST_DEBUG("Detection preprocessing: original=%dx%d, resized=%dx%d, padded=%dx%d",
              image.cols, image.rows, new_width, new_height, input_size_, input_size_);
}

std::vector<Detection> DeepsortProcessor::PostprocessDetection(lynsdk::LynData& output_data,
                                                               const cv::Size& original_size) {
    // Move output to CPU for processing
    lynsdk::CPUData cpu_output(model_detect_->get_outputs_size(), 1);
    output_data.read(cpu_output);
    
    // Prepare post-processing info for Lynxi YOLOv8 function
    YoloPostProcessInfo_t post_info;
    memset(&post_info, 0, sizeof(YoloPostProcessInfo_t));
    post_info.class_num = 2;  // COCO dataset has 80 classes
    post_info.is_pad_resize = 1;  // We use letterbox (pad resize)
    post_info.score_threshold = conf_threshold_;
    post_info.nms_threshold = nms_threshold_;
    post_info.nms_top_k = 500;
    post_info.width = input_size_;
    post_info.height = input_size_;
    post_info.ori_width = original_size.width;
    post_info.ori_height = original_size.height;
    post_info.output_tensor = (void*)cpu_output.pointer();
    
    // Call Lynxi YOLOv8 post-processing function
    std::vector<::Detection> lynxi_detections = Yolov8sPostProcess(&post_info);
    
    // Convert Lynxi Detection format to our Detection format
    std::vector<Detection> detections;
    detections.reserve(lynxi_detections.size());
    
    for (const auto& lyn_det : lynxi_detections) {
        cv::Rect2f bbox(lyn_det.bbox.xmin, lyn_det.bbox.ymin,
                       lyn_det.bbox.xmax - lyn_det.bbox.xmin,
                       lyn_det.bbox.ymax - lyn_det.bbox.ymin);
        
        std::string class_name = (lyn_det.id < static_cast<int>(class_names_.size()))
                                ? class_names_[lyn_det.id] : "unknown";
        
        detections.emplace_back(bbox, lyn_det.score, lyn_det.id, class_name);
    }
    
    GST_DEBUG("Post-processing: %zu detections after YOLOv8 processing", detections.size());
    
    return detections;
}

void DeepsortProcessor::ApplyNms(std::vector<Detection>& detections) {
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

float DeepsortProcessor::CalculateIou(const cv::Rect2f& box1, const cv::Rect2f& box2) {
    float x1 = std::max(box1.x, box2.x);
    float y1 = std::max(box1.y, box2.y);
    float x2 = std::min(box1.x + box1.width, box2.x + box2.width);
    float y2 = std::min(box1.y + box1.height, box2.y + box2.height);
    
    if (x2 <= x1 || y2 <= y1) return 0.0f;
    
    float intersection = (x2 - x1) * (y2 - y1);
    float union_area = box1.area() + box2.area() - intersection;
    
    return union_area > 0 ? intersection / union_area : 0.0f;
}

//==============================================================================
// Helper Methods - Feature Extraction
//==============================================================================

std::vector<cv::Mat> DeepsortProcessor::ExtractROIs(const cv::Mat& image,
                                                     const std::vector<Detection>& detections) {
    std::vector<cv::Mat> rois;
    rois.reserve(detections.size());
    
    for (const auto& det : detections) {
        // Ensure bbox is within image bounds
        cv::Rect roi_rect(
            std::max(0, static_cast<int>(det.bbox.x)),
            std::max(0, static_cast<int>(det.bbox.y)),
            std::min(static_cast<int>(det.bbox.width), 
                    image.cols - static_cast<int>(det.bbox.x)),
            std::min(static_cast<int>(det.bbox.height), 
                    image.rows - static_cast<int>(det.bbox.y))
        );
        
        if (roi_rect.width > 0 && roi_rect.height > 0) {
            cv::Mat roi = image(roi_rect);
            rois.push_back(roi);
        } else {
            // Add a small dummy image if ROI is invalid
            rois.push_back(cv::Mat::zeros(64, 32, CV_8UC3));
        }
    }
    
    return rois;
}

void DeepsortProcessor::PreprocessROIForFeature(const cv::Mat& roi, lynsdk::LynData& input_data) {
    // Resize ROI to feature model input size (128x256)
    cv::Mat resized_roi;
    cv::resize(roi, resized_roi, cv::Size(feature_width_, feature_height_));
    
    // Copy data to Lynxi device memory
    size_t roi_size = feature_width_ * feature_height_ * 3 * sizeof(int8_t);
    lynMemcpy(input_data.pointer(), resized_roi.ptr(), roi_size, ClientToServer);
}

std::vector<FEATURE> DeepsortProcessor::ExtractFeatures(const cv::Mat& image,
                                                        const std::vector<Detection>& detections) {
    std::vector<FEATURE> features;
    
    if (detections.empty()) {
        return features;
    }
    
    Environment::GetInstance()->setContext(device_id_);
    
    // Extract ROIs from detections
    std::vector<cv::Mat> rois = ExtractROIs(image, detections);
    const auto extract_size = std::min((uint32_t)rois.size(), MAX_BATCH);
    features.resize(extract_size);
    
    // Process each ROI individually for feature extraction
    for (size_t i = 0; i < extract_size; ++i) {
        // 1. Preprocess single ROI
        lynsdk::LynData input_data(model_feature_->get_inputs_size(), 1);
        PreprocessROIForFeature(rois[i], input_data);
        
        // 2. Create output buffer for feature vector
        lynsdk::LynData output_data(model_feature_->get_outputs_size(), 1);
        
        // 3. Run inference
        model_feature_->predict(*send_stream_feature_, *recv_stream_feature_, 
                               input_data, output_data);
        send_stream_feature_->wait();
        recv_stream_feature_->wait();
        
        // 4. Read feature vector to CPU (512 dimensions)
        lynsdk::CPUData cpu_output(model_feature_->get_outputs_size(), 1);
        output_data.read(cpu_output);
        
        // 5. Convert to FEATURE format (Eigen vector)
        FEATURE feat;
        const int16_t* feature_ptr = reinterpret_cast<const int16_t*>(cpu_output.pointer());
        for (int j = 0; j < k_feature_dim; ++j) {
            feat[j] = COMMON::half2float(feature_ptr[j]);
        }
        features[i] = feat;
        
        GST_DEBUG("Extracted feature %zu/%zu for detection", i + 1, rois.size());
    }
    
    GST_DEBUG("Feature extraction completed: %zu features extracted", features.size());
    
    return features;
}

//==============================================================================
// Helper Methods - Visualization
//==============================================================================

void DeepsortProcessor::DrawTrackingResults(cv::Mat& image,
                                            const std::vector<TrackingResult>& results) {
    for (const auto& result : results) {
        cv::Scalar color = GetTrackColor(result.track_id);
        
        // Draw bounding box
        cv::rectangle(image, result.bbox, color, 3);
        
        // Draw label with track ID
        std::string label = "ID:" + std::to_string(result.track_id) + " " + result.class_name;
        
        int baseline = 0;
        cv::Size label_size = cv::getTextSize(label, cv::FONT_HERSHEY_SIMPLEX, 
                                              0.7, 2, &baseline);
        
        cv::Point label_origin(result.bbox.x, result.bbox.y - 10);
        if (label_origin.y < 0) label_origin.y = 20;
        
        // Draw label background
        cv::rectangle(image,
                     cv::Point(label_origin.x, label_origin.y - label_size.height - 5),
                     cv::Point(label_origin.x + label_size.width,
                              label_origin.y + 5),
                     color, cv::FILLED);
        
        // Draw label text
        cv::putText(image, label, label_origin, cv::FONT_HERSHEY_SIMPLEX, 0.7,
                   cv::Scalar(255, 255, 255), 2);
    }
}

cv::Scalar DeepsortProcessor::GetTrackColor(int track_id) {
    // Generate consistent color for each track_id
    static std::vector<cv::Scalar> colors;
    
    if (colors.empty()) {
        std::mt19937 gen(42); // Fixed seed for consistency
        std::uniform_int_distribution<> dis(0, 255);
        
        for (int i = 0; i < 100; ++i) {
            colors.emplace_back(dis(gen), dis(gen), dis(gen));
        }
    }
    
    return colors[track_id % colors.size()];
}

//==============================================================================
// Helper Methods - Utils
//==============================================================================

void DeepsortProcessor::ResetStatistics() {
    tracked_objects_ = 0;
    processed_frames_ = 0;
}

std::vector<std::string> DeepsortProcessor::GetCocoClassNames() {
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

PropertyDefinitions DeepsortProcessor::GetPropertyDefinitions() const {
    PropertyDefinitions definitions;
    
    // Detection model path property
    PropertyDefinition detect_model_def(DETECT_MODEL_PATH_KEY, PROPERTY_TYPE_STRING,
                                       PropertyValue("data/yolov8n_mps.torchscript"),
                                       "Path to YOLOv8 detection model");
    definitions.emplace_back(detect_model_def);
    
    // Feature model path property
    PropertyDefinition feature_model_def(FEATURE_MODEL_PATH_KEY, PROPERTY_TYPE_STRING,
                                        PropertyValue("data/osnet_reid.torchscript"),
                                        "Path to ReID feature extraction model");
    definitions.emplace_back(feature_model_def);
    
    // Input size property
    PropertyDefinition input_size_def(INPUT_SIZE_KEY, PROPERTY_TYPE_INTEGER,
                                     PropertyValue(640),
                                     "Detection model input size");
    input_size_def.min_value = Optional<PropertyValue>(PropertyValue(320));
    input_size_def.max_value = Optional<PropertyValue>(PropertyValue(1280));
    definitions.emplace_back(input_size_def);
    
    // Confidence threshold property
    PropertyDefinition conf_threshold_def(CONFIDENCE_THRESHOLD_KEY, PROPERTY_TYPE_FLOAT,
                                         PropertyValue(0.5f),
                                         "Detection confidence threshold");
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
    
    // Max cosine distance property
    PropertyDefinition max_cosine_def(MAX_COSINE_DISTANCE_KEY, PROPERTY_TYPE_FLOAT,
                                     PropertyValue(0.2f),
                                     "Maximum cosine distance for DeepSort matching");
    max_cosine_def.min_value = Optional<PropertyValue>(PropertyValue(0.0f));
    max_cosine_def.max_value = Optional<PropertyValue>(PropertyValue(1.0f));
    definitions.emplace_back(max_cosine_def);
    
    // NN budget property
    PropertyDefinition nn_budget_def(NN_BUDGET_KEY, PROPERTY_TYPE_INTEGER,
                                    PropertyValue(100),
                                    "Maximum number of features to store per track");
    nn_budget_def.min_value = Optional<PropertyValue>(PropertyValue(1));
    nn_budget_def.max_value = Optional<PropertyValue>(PropertyValue(1000));
    definitions.emplace_back(nn_budget_def);
    
    // Max age property
    PropertyDefinition max_age_def(MAX_AGE_KEY, PROPERTY_TYPE_INTEGER,
                                  PropertyValue(30),
                                  "Maximum frames to keep alive a track without update");
    max_age_def.min_value = Optional<PropertyValue>(PropertyValue(1));
    max_age_def.max_value = Optional<PropertyValue>(PropertyValue(200));
    definitions.emplace_back(max_age_def);
    
    // Draw tracks property
    PropertyDefinition draw_tracks_def(DRAW_TRACKS_KEY, PROPERTY_TYPE_BOOLEAN,
                                      PropertyValue(true),
                                      "Draw tracking results on output frames");
    definitions.emplace_back(draw_tracks_def);
    
    return definitions;
}

bool DeepsortProcessor::SetProperty(const std::string& name, const PropertyValue& value) {
    auto defines = GetPropertyDefinitions();
    auto it = std::find_if(defines.begin(), defines.end(), [&name](PropertyDefinition& m){
        return m.name == name;
    });
    
    if (it != defines.end() && it->ValidateValue(value)) {
        bool needs_reconfiguration = false;
        
        if (name == DETECT_MODEL_PATH_KEY) {
            detect_model_path_ = value.Get<std::string>();
            needs_reconfiguration = true;
        } else if (name == FEATURE_MODEL_PATH_KEY) {
            feature_model_path_ = value.Get<std::string>();
            needs_reconfiguration = true;
        } else if (name == INPUT_SIZE_KEY) {
            input_size_ = value.Get<int>();
            needs_reconfiguration = true;
        } else if (name == CONFIDENCE_THRESHOLD_KEY) {
            conf_threshold_ = value.Get<float>();
        } else if (name == NMS_THRESHOLD_KEY) {
            nms_threshold_ = value.Get<float>();
        } else if (name == MAX_COSINE_DISTANCE_KEY) {
            max_cosine_distance_ = value.Get<float>();
            // Recreate tracker with new distance
            tracker_ = std::make_unique<tracker>(max_cosine_distance_, nn_budget_,
                                                0.7f, max_age_, n_init_);
        } else if (name == NN_BUDGET_KEY) {
            nn_budget_ = value.Get<int>();
            // Recreate tracker with new budget
            tracker_ = std::make_unique<tracker>(max_cosine_distance_, nn_budget_,
                                                0.7f, max_age_, n_init_);
        } else if (name == MAX_AGE_KEY) {
            max_age_ = value.Get<int>();
            // Recreate tracker with new max age
            tracker_ = std::make_unique<tracker>(max_cosine_distance_, nn_budget_,
                                                0.7f, max_age_, n_init_);
        } else if (name == DRAW_TRACKS_KEY) {
            draw_tracks_ = value.Get<bool>();
        } else {
            return false;
        }
        
        // Reconfigure if needed
        if (needs_reconfiguration && models_initialized_) {
            models_initialized_ = false;
            InitializeModels();
        }
        
        return true;
    } else {
        GST_WARNING("SetProperty error: can't find property '%s' or value is invalid!", 
                   name.c_str());
        return false;
    }
}

PropertyValue DeepsortProcessor::GetProperty(const std::string& name) const {
    if (name == DETECT_MODEL_PATH_KEY) {
        return PropertyValue(detect_model_path_);
    } else if (name == FEATURE_MODEL_PATH_KEY) {
        return PropertyValue(feature_model_path_);
    } else if (name == INPUT_SIZE_KEY) {
        return PropertyValue(input_size_);
    } else if (name == CONFIDENCE_THRESHOLD_KEY) {
        return PropertyValue(conf_threshold_);
    } else if (name == NMS_THRESHOLD_KEY) {
        return PropertyValue(nms_threshold_);
    } else if (name == MAX_COSINE_DISTANCE_KEY) {
        return PropertyValue(max_cosine_distance_);
    } else if (name == NN_BUDGET_KEY) {
        return PropertyValue(nn_budget_);
    } else if (name == MAX_AGE_KEY) {
        return PropertyValue(max_age_);
    } else if (name == DRAW_TRACKS_KEY) {
        return PropertyValue(draw_tracks_);
    }
    
    // Return default string value for unknown properties
    return PropertyValue(std::string(""));
}

} // namespace msf

