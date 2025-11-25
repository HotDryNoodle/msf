/* MSF DeepSort Processor Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "deepsort_mps_processor.hpp"
#include <gst/gst.h>
#include <glib.h>
#include <algorithm>
#include <cstring>
#include <random>
#include <ctime>
#include "meta_factory.hpp"
#include "unit.hpp"

// Register GStreamer element with property support
DEFINE_GST_ALGORITHM_ELEMENT_WITH_PROPERTIES(
                                            msf::DeepsortProcessor,
                                            "DeepSortTracking",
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
#define USE_MPS_KEY             "use-mps"
#define DRAW_TRACKS_KEY         "draw-tracks"

DeepsortProcessor::DeepsortProcessor()
    : detect_model_path_("../../data/yolov8n_mps.torchscript"),
      feature_model_path_("../../data/osnet_reid.torchscript"),
      input_size_(640),
      feature_height_(256),
      feature_width_(128),
      conf_threshold_(0.5f),
      nms_threshold_(0.45f),
      max_cosine_distance_(0.2f),
      nn_budget_(100),
      max_age_(30),
      n_init_(3),
      use_mps_(true),
      draw_tracks_(true),
      tracked_objects_(0),
      processed_frames_(0),
      device_(at::kMPS),
      tracker_id_(std::time(nullptr)),
      models_initialized_(false) {
    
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
        
        // 6. Create and add TrackingMeta to output buffer
        if (!tracks.empty()) {
            MetaTrackingImpl tracking_meta;
            tracking_meta.tracked_count = tracks.size();
            tracking_meta.tracks.reserve(tracks.size());
            
            for (const auto& track : tracks) {
                TrackingObject obj(
                    track.track_id,
                    track.bbox.x,
                    track.bbox.y,
                    track.bbox.width,
                    track.bbox.height,
                    track.confidence,
                    track.class_id,
                    track.class_name.c_str()
                );
                tracking_meta.tracks.push_back(obj);
            }
            
            // Add meta to output buffer
            bool success = MetaFactory::AddMetaToBuffer<MetaTrackingImpl>(out_frame.buffer, tracking_meta);
            if (!success) {
                GST_WARNING("Failed to add tracking meta to buffer");
            } else {
                GST_DEBUG("Added tracking meta with %zu objects to buffer", tracks.size());
            }
        }
        
    } catch (const std::exception& e) {
        // Handle MPS device fallback
        if (device_.type() == at::kMPS && 
            std::string(e.what()).find("mps") != std::string::npos) {
            GST_WARNING("MPS device error, falling back to CPU: %s", e.what());
            device_ = at::Device(at::kCPU);
            detect_module_.to(device_);
            feature_module_.to(device_);
            models_initialized_ = false; // Reinitialize with CPU
            return ProcessFrame(in_frame, out_frame); // Retry with CPU
        }
        
        GST_ERROR("DeepSort processing failed: %s", e.what());
        return GST_FLOW_ERROR;
    }
    
    return GST_FLOW_OK;
}

GstFlowReturn DeepsortProcessor::ProcessFrameIp(GstVideoFrame& frame) {
    // Initialize models on first frame
    if (!models_initialized_) {
        if (!InitializeModels()) {
            GST_ERROR("Failed to initialize models");
            return GST_FLOW_ERROR;
        }
        models_initialized_ = true;
    }
    
    // Get frame information
    GstVideoFormat format = GST_VIDEO_FRAME_FORMAT(&frame);
    int width = GST_VIDEO_FRAME_WIDTH(&frame);
    int height = GST_VIDEO_FRAME_HEIGHT(&frame);
    
    GST_DEBUG("Processing frame in-place: %dx%d, format=%s", 
              width, height, gst_video_format_to_string(format));
    
    try {
        // 1. Convert GstVideoFrame to OpenCV Mat (read-only, no modification needed)
        cv::Mat input_image = util::ConvertGstFrameToMat(frame);
        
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
        
        // Draw tracks if enabled (drawing only adds lines, doesn't change image size)
        if (draw_tracks_ && !tracks.empty()) {
            DrawTrackingResults(input_image, tracks);
        }
        
        // The frame buffer already contains the original image data
        
        // 5. Create and add TrackingMeta to buffer
        if (!tracks.empty()) {
            MetaTrackingImpl tracking_meta;
            tracking_meta.tracked_count = tracks.size();
            tracking_meta.tracks.reserve(tracks.size());
            
            for (const auto& track : tracks) {
                TrackingObject obj(
                    track.track_id,
                    track.bbox.x,
                    track.bbox.y,
                    track.bbox.width,
                    track.bbox.height,
                    track.confidence,
                    track.class_id,
                    track.class_name.c_str()
                );
                tracking_meta.tracks.push_back(obj);
            }
            
            // Add meta to buffer (in-place mode, buffer is the same)
            bool success = MetaFactory::AddMetaToBuffer<MetaTrackingImpl>(frame.buffer, tracking_meta);
            if (!success) {
                GST_WARNING("Failed to add tracking meta to buffer");
            } else {
                GST_DEBUG("Added tracking meta with %zu objects to buffer", tracks.size());
            }
        }
        
    } catch (const std::exception& e) {
        // Handle MPS device fallback
        if (device_.type() == at::kMPS && 
            std::string(e.what()).find("mps") != std::string::npos) {
            GST_WARNING("MPS device error, falling back to CPU: %s", e.what());
            device_ = at::Device(at::kCPU);
            detect_module_.to(device_);
            feature_module_.to(device_);
            models_initialized_ = false; // Reinitialize with CPU
            return ProcessFrameIp(frame); // Retry with CPU
        }
        
        GST_ERROR("DeepSort processing failed: %s", e.what());
        return GST_FLOW_ERROR;
    }
    
    return GST_FLOW_OK;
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
        GST_INFO("Initializing DeepSort models...");
        
        // 1. Load YOLOv8 detection model
        GST_INFO("Loading detection model: %s", detect_model_path_.c_str());
        detect_module_ = torch::jit::load(detect_model_path_);
        detect_module_.eval();
        
        // 2. Load feature extraction model
        GST_INFO("Loading feature extraction model: %s", feature_model_path_.c_str());
        feature_module_ = torch::jit::load(feature_model_path_);
        feature_module_.eval();
        
        // 3. Set device (MPS or CPU)
        if (use_mps_) {
            try {
                // Test MPS device availability
                at::Device mps_device(at::kMPS);
                at::Tensor test_tensor = at::rand({2, 2}, mps_device);
                device_ = mps_device;
                GST_INFO("✅ Using MPS device for inference");
            } catch (const std::exception& e) {
                device_ = at::Device(at::kCPU);
                GST_WARNING("⚠️  MPS not available, using CPU device: %s", e.what());
            }
        } else {
            device_ = at::Device(at::kCPU);
            GST_INFO("🔄 Using CPU device for inference");
        }
        
        // 4. Move models to device
        detect_module_.to(device_);
        feature_module_.to(device_);
        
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
    // Preprocess image for YOLOv8
    at::Tensor input_tensor = PreprocessForDetection(image);
    
    // Model inference
    std::vector<torch::jit::IValue> inputs;
    inputs.emplace_back(input_tensor);
    
    at::Tensor output;
    {
        at::NoGradGuard no_grad;
        output = detect_module_.forward(inputs).toTensor();
    }
    
    // Postprocess and get detections
    cv::Size original_size(image.cols, image.rows);
    std::vector<Detection> detections = PostprocessDetection(output, original_size);
    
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

at::Tensor DeepsortProcessor::PreprocessForDetection(const cv::Mat& image) {
    // Resize with aspect ratio preservation
    float scale = std::min(static_cast<float>(input_size_) / image.cols,
                          static_cast<float>(input_size_) / image.rows);
    
    int new_width = static_cast<int>(image.cols * scale);
    int new_height = static_cast<int>(image.rows * scale);
    
    cv::Mat resized_image;
    cv::resize(image, resized_image, cv::Size(new_width, new_height));
    
    // Create padded image
    cv::Mat padded_image = cv::Mat::zeros(input_size_, input_size_, CV_8UC3);
    int pad_x = (input_size_ - new_width) / 2;
    int pad_y = (input_size_ - new_height) / 2;
    
    resized_image.copyTo(padded_image(cv::Rect(pad_x, pad_y, new_width, new_height)));

    // Convert to float and normalize
    padded_image.convertTo(padded_image, CV_32F, 1.0 / 255.0);
    
    // Convert to tensor (HWC -> CHW)
    at::Tensor tensor = at::from_blob(padded_image.data, 
                                        {input_size_, input_size_, 3}, 
                                        at::kFloat);
    tensor = tensor.permute({2, 0, 1}); // HWC -> CHW
    tensor = tensor.unsqueeze(0);       // Add batch dimension
    
    // Move to device
    tensor = tensor.to(device_);
    
    return tensor;
}

std::vector<Detection> DeepsortProcessor::PostprocessDetection(const at::Tensor& output,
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
            cv::Mat roi = image(roi_rect).clone();
            rois.push_back(roi);
        } else {
            // Add a small dummy image if ROI is invalid
            rois.push_back(cv::Mat::zeros(64, 32, CV_8UC3));
        }
    }
    
    return rois;
}

at::Tensor DeepsortProcessor::PreprocessForFeature(const std::vector<cv::Mat>& rois) {
    if (rois.empty()) {
        return at::Tensor();
    }
    
    std::vector<at::Tensor> tensors;
    tensors.reserve(rois.size());
    
    for (const auto& roi : rois) {
        // Resize to feature model input size (128x256)
        cv::Mat resized;
        cv::resize(roi, resized, cv::Size(feature_width_, feature_height_));
        
        // Convert to float and normalize
        cv::Mat float_image;
        resized.convertTo(float_image, CV_32F, 1.0 / 255.0);
        
        // Convert to tensor (HWC -> CHW)
        at::Tensor tensor = at::from_blob(float_image.data,
                                         {feature_height_, feature_width_, 3},
                                         at::kFloat).clone();
        tensor = tensor.permute({2, 0, 1}); // HWC -> CHW
        
        tensors.push_back(tensor);
    }
    
    // Stack into batch
    at::Tensor batch = at::stack(tensors);
    batch = batch.to(device_);
    
    return batch;
}

std::vector<FEATURE> DeepsortProcessor::ExtractFeatures(const cv::Mat& image,
                                                        const std::vector<Detection>& detections) {
    std::vector<FEATURE> features;
    
    if (detections.empty()) {
        return features;
    }
    
    // Extract ROIs
    std::vector<cv::Mat> rois = ExtractROIs(image, detections);
    
    // Preprocess for feature extraction
    at::Tensor batch = PreprocessForFeature(rois);
    
    // Feature extraction inference
    at::Tensor feature_output;
    {
        at::NoGradGuard no_grad;
        std::vector<torch::jit::IValue> inputs;
        inputs.emplace_back(batch);
        feature_output = feature_module_.forward(inputs).toTensor();
    }
    
    // Move to CPU and convert to FEATURE format
    feature_output = feature_output.to(at::kCPU);
    auto feature_accessor = feature_output.accessor<float, 2>();
    
    features.resize(detections.size());
    for (size_t i = 0; i < detections.size(); ++i) {
        for (int j = 0; j < k_feature_dim; ++j) {
            features[i][j] = feature_accessor[i][j];
        }
    }
    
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
    
    // Use MPS property
    PropertyDefinition use_mps_def(USE_MPS_KEY, PROPERTY_TYPE_BOOLEAN,
                                  PropertyValue(true),
                                  "Use Metal Performance Shaders (MPS) acceleration");
    definitions.emplace_back(use_mps_def);
    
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
        } else if (name == USE_MPS_KEY) {
            use_mps_ = value.Get<bool>();
            needs_reconfiguration = true;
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
    } else if (name == USE_MPS_KEY) {
        return PropertyValue(use_mps_);
    } else if (name == DRAW_TRACKS_KEY) {
        return PropertyValue(draw_tracks_);
    }
    
    // Return default string value for unknown properties
    return PropertyValue(std::string(""));
}

} // namespace msf

