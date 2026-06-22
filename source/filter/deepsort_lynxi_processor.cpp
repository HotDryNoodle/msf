/* MSF DeepSort Processor Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "deepsort_lynxi_processor.hpp"
#include <gst/gst.h>
#include <glib.h>
#include <algorithm>
#include <cstring>
#include <random>
#include <ctime>
#include <cmath>
#include <future>

// Lynxi detection post-processing
#include "detect.h"
#include "typeConv.h"
#include "yolovXPostProcess.h"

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

using lynsdk::utils::DataPool;
using lynsdk::utils::Queue;
using lynsdk::utils::QueueClosed;

bool DeepsortCutter::get_next(ImageInfo& res) {
    size_t max_x = static_cast<size_t>(std::ceil(static_cast<float>(width_ - crop_) /
                                                 static_cast<float>(stride_))) +
                   1;
    size_t max_y = static_cast<size_t>(std::ceil(static_cast<float>(height_ - crop_) /
                                                 static_cast<float>(stride_))) +
                   1;
    std::lock_guard<std::mutex> lock(mutex_);
    ++index_;
    if (index_ > (max_x * max_y)) {
        return false;
    }
    res.x_offset = ((index_ - 1) % max_x) * stride_;
    res.y_offset = ((index_ - 1) / max_x) * stride_;

    res.x_offset =
        (res.x_offset + crop_ > width_) ? (width_ - crop_) : res.x_offset;
    res.y_offset =
        (res.y_offset + crop_ > height_) ? (height_ - crop_) : res.y_offset;

    return true;
}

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
#define PROCESS_MODE_KEY        "process-mode"
#define CUTTER_STRIDE_KEY       "cutter-stride"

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
      max_age_(50),
      n_init_(2),
      ema_alpha_(0.9f),
      mc_lambda_(0.98f),
      draw_tracks_(true),
      tracked_objects_(0),
      processed_frames_(0),
      tracker_id_(std::time(nullptr)),
      models_initialized_(false),
      device_id_(0),
      send_stream_detect_(nullptr),
      recv_stream_detect_(nullptr),
      send_stream_feature_(nullptr),
      recv_stream_feature_(nullptr),
      use_cutter_mode_(false),
      cutter_stride_(0),
      input_format_(GST_VIDEO_FORMAT_UNKNOWN) {
    
    // Initialize Private class names
    class_names_ = GetPrivateClassNames();
    
    // Create DeepSort tracker
    tracker_ = std::make_unique<tracker>(max_cosine_distance_, nn_budget_, 
                                        0.8f, max_age_, n_init_, ema_alpha_, mc_lambda_);
    
    GST_INFO("DeepSort processor created with tracker ID: %lld", 
             static_cast<long long>(tracker_id_));
    
    if (InitializeModels()) models_initialized_ = true;
    
}

DeepsortProcessor::~DeepsortProcessor() {
    GST_INFO("DeepSort processor destroyed, processed %llu frames, tracked %llu objects",
             static_cast<unsigned long long>(processed_frames_),
             static_cast<unsigned long long>(tracked_objects_));
    
    // Ensure queues are closed
    q_image_.close();
    q_infer_result_.close();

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
    input_format_ = GST_VIDEO_FRAME_FORMAT(&in_frame);
    const bool is_gray = (input_format_ == GST_VIDEO_FORMAT_GRAY8);
    int width = GST_VIDEO_FRAME_WIDTH(&in_frame);
    int height = GST_VIDEO_FRAME_HEIGHT(&in_frame);
    
    GST_DEBUG("Processing frame: %dx%d, format=%s", 
              width, height, gst_video_format_to_string(input_format_));
    
    try {
        // 1. Convert GstVideoFrame to OpenCV Mat (read from in_frame)
        cv::Mat input_image = util::ConvertGstFrameToMat(in_frame);
        cv::Mat processed_image;
        if (is_gray) {
            processed_image = cv::Mat(input_image.size(), CV_8UC1,
                                      GST_VIDEO_FRAME_PLANE_DATA(&out_frame, 0),
                                      GST_VIDEO_FRAME_PLANE_STRIDE(&out_frame, 0));
        } else {
            processed_image = cv::Mat(input_image.size(), CV_8UC3,
                                      GST_VIDEO_FRAME_PLANE_DATA(&out_frame, 0),
                                      GST_VIDEO_FRAME_PLANE_STRIDE(&out_frame, 0));
        }
        input_image.copyTo(processed_image);
        
        // 2. Stage 1: YOLOv8 Object Detection
        std::vector<Detection> detections = use_cutter_mode_
                                                ? RunDetectionWithCutter(input_image)
                                                : RunDetection(input_image);
        
        GST_DEBUG("Detected %zu objects", detections.size());
        
        // 3. Stage 2: Feature Extraction and Conversion
        DETECTIONS deepsort_detections = ExtractFeaturesAndConvert(input_image, detections);
        
        // 4. Stage 3: DeepSort Tracking (with ECC camera motion compensation)
// 扩大deepsort_detections的bbox方便，kalmanfilter追踪
DETECTIONS detections_external_bbox;
detections_external_bbox.reserve(deepsort_detections.size());
const double k_scale = 15;
for (auto& detection : deepsort_detections) {
    DETECTION_ROW tmp;
    auto xyah = detection.to_xyah();
tmp.tlwh[0] = xyah[0] - xyah[2] * xyah[3] * k_scale / 2.;
tmp.tlwh[1] = xyah[1] - xyah[3] * k_scale / 2.;

tmp.tlwh[2] = xyah[2] * xyah[3] * k_scale;
tmp.tlwh[3] = xyah[3] * k_scale;
    tmp.class_label = detection.class_label;
    tmp.confidence = detection.confidence;
    tmp.feature = detection.feature;
    detections_external_bbox.emplace_back(tmp);
}
        std::vector<TrackingResult> tracks = RunTracking(input_image, detections_external_bbox);
        
// 缩小 检测的框，回归到原始图片
for (auto& track : tracks) {
    auto r = track.bbox;
    float newW = r.width / k_scale ;
    float newH = r.height / k_scale;
    float newX = r.x + (r.width  - newW) * 0.5f;
    float newY = r.y + (r.height - newH) * 0.5f;
    track.bbox = cv::Rect2f(newX, newY, newW, newH);
}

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

bool DeepsortProcessor::SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) {
    if (GST_VIDEO_INFO_FORMAT(&in_info) == GST_VIDEO_INFO_FORMAT(&out_info)) {
        return true;
    }
    else return false;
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

void DeepsortProcessor::PreprocessThreadForCutter(const cv::Mat& origin,
                                                  DeepsortCutter& cutter,
                                                  bool& preproc_exit) {
    Environment::GetInstance()->setContext(device_id_);
    auto tensorInput = model_detect_->get_model_desc().input.at(0);
    const size_t modelWidth = tensorInput.dims.at(2);
    const size_t modelHeight = tensorInput.dims.at(1);

    ImageInfo info{0, 0, 0};
    while (cutter.get_next(info)) {
        cv::Rect roi_rect(info.x_offset, info.y_offset,
                          static_cast<int>(modelWidth),
                          static_cast<int>(modelHeight));
        cv::Mat roi = origin(roi_rect);
        cv::Mat model_input;
        if (roi.channels() == 1) {
            cv::cvtColor(roi, model_input, cv::COLOR_GRAY2RGB);
        } else {
            model_input = roi;
        }

        auto inPool = std::make_shared<DataPool<lynsdk::LynData>>(2, model_detect_->get_inputs_size(), 1);
        std::shared_ptr<Image4Infer> img(new Image4Infer{inPool->get(), info},
                                         [inPool](Image4Infer* p) {
                                             inPool->put(p->imgData);
                                             delete p;
                                         });
        const size_t channels = static_cast<size_t>(model_input.channels());
        lynMemcpy(img->imgData.pointer(), model_input.ptr(),
                  modelWidth * modelHeight * channels, ClientToServer);
        q_image_.put(img);
    }

    {
        std::lock_guard<std::mutex> l(mtx_preproc_exit_);
        preproc_exit = true;
        if (q_image_.size() == 0) {
            q_image_.close();
        }
    }
}

void DeepsortProcessor::InferThreadForCutter(bool& preproc_exit, bool& infer_exit) {
    Environment::GetInstance()->setContext(device_id_);
    auto outPool = std::make_shared<DataPool<lynsdk::LynData>>(2, model_detect_->get_outputs_size(), 1);

    while (true) {
        {
            std::lock_guard<std::mutex> l(mtx_preproc_exit_);
            if ((!q_image_.size()) && preproc_exit) {
                break;
            }
        }

        std::shared_ptr<Image4Infer> img;
        try {
            img = q_image_.get();
        } catch (const QueueClosed&) {
            break;
        }

        lynsdk::LynData modelOut = outPool->get();
        model_detect_->predict(*send_stream_detect_, *recv_stream_detect_, img->imgData, modelOut);

        send_stream_detect_->wait();
        recv_stream_detect_->wait();

        std::shared_ptr<InferRes> inferResult(new InferRes{modelOut, img->imgInfo},
                                              [outPool](InferRes* p) {
                                                  outPool->put(p->inferData);
                                                  delete p;
                                              });

        q_infer_result_.put(inferResult);
    }

    {
        std::lock_guard<std::mutex> l(mtx_infer_exit_);
        infer_exit = true;
        if (q_infer_result_.size() == 0) {
            q_infer_result_.close();
        }
    }
}

void DeepsortProcessor::PostProcessThreadForCutter(bool& infer_exit,
                                                   const cv::Size& model_size,
                                                   std::vector<Detection>& merged) {
    while (true) {
        {
            std::lock_guard<std::mutex> l(mtx_infer_exit_);
            if ((!q_infer_result_.size()) && infer_exit) {
                break;
            }
        }

        std::shared_ptr<InferRes> inferResult;
        try {
            inferResult = q_infer_result_.get();
        } catch (const QueueClosed&) {
            break;
        }

        auto dets = PostprocessDetectionCutter(inferResult->inferData, model_size);
        for (auto& det : dets) {
            det.bbox.x += static_cast<float>(inferResult->imgInfo.x_offset);
            det.bbox.y += static_cast<float>(inferResult->imgInfo.y_offset);
        }
        merged.insert(merged.end(), dets.begin(), dets.end());
    }
}

std::vector<Detection> DeepsortProcessor::RunDetectionWithCutter(const cv::Mat& image) {
    Environment::GetInstance()->setContext(device_id_);
    q_image_.open_queue();
    q_infer_result_.open_queue();

    auto tensorInput = model_detect_->get_model_desc().input.at(0);
    const size_t modelWidth = tensorInput.dims.at(2);
    const size_t modelHeight = tensorInput.dims.at(1);
    const size_t stride = cutter_stride_ > 0
                              ? static_cast<size_t>(cutter_stride_)
                              : static_cast<size_t>(std::round(modelWidth * 0.78125f));

    DeepsortCutter cutter(static_cast<size_t>(image.cols), static_cast<size_t>(image.rows),
                          modelWidth, stride);

    bool preproc_exit = false;
    bool infer_exit = false;
    std::vector<Detection> merged_detections;

    task_preprocess_.emplace_back(std::async(std::launch::async,
                                             &DeepsortProcessor::PreprocessThreadForCutter,
                                             this, std::cref(image), std::ref(cutter),
                                             std::ref(preproc_exit)));

    task_infer_.emplace_back(std::async(std::launch::async,
                                        &DeepsortProcessor::InferThreadForCutter,
                                        this, std::ref(preproc_exit),
                                        std::ref(infer_exit)));

    task_post_.emplace_back(std::async(std::launch::async,
                                       &DeepsortProcessor::PostProcessThreadForCutter,
                                       this, std::ref(infer_exit),
                                       cv::Size(static_cast<int>(modelWidth), static_cast<int>(modelHeight)),
                                       std::ref(merged_detections)));

    for (auto& t : task_preprocess_) { t.wait(); }
    task_preprocess_.clear();

    for (auto& t : task_infer_) { t.wait(); }
    task_infer_.clear();

    for (auto& t : task_post_) { t.wait(); }
    task_post_.clear();

    ApplyNms(merged_detections);
    return merged_detections;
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
    const size_t convert_size = std::min(detections.size(), features.size());
    deepsort_detections.resize(convert_size);
    for (size_t i = 0; i < convert_size; ++i) {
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

cv::Mat DeepsortProcessor::ComputeEccWarp(const cv::Mat& image) {
    // Match boxmot ECC CMC behavior (default: translation, scale=0.15)
    cv::Mat warp_matrix = cv::Mat::eye(2, 3, CV_32F);
    if (!use_cmc_ || image.empty()) return warp_matrix;

    cv::Mat gray;
    if (image.channels() == 3) {
        cv::cvtColor(image, gray, cv::COLOR_BGR2GRAY);
    } else {
        gray = image;
    }

    cv::Mat gray_scaled;
    if (cmc_scale_ > 0.0f && cmc_scale_ < 1.0f) {
        cv::resize(gray, gray_scaled, cv::Size(), cmc_scale_, cmc_scale_, cv::INTER_AREA);
    } else {
        gray_scaled = gray;
    }

    // ECC expects single-channel images
    if (gray_scaled.empty()) return warp_matrix;

    if (cmc_prev_.empty()) {
        cmc_prev_ = gray_scaled.clone();
        return warp_matrix;
    }

    try {
        cv::findTransformECC(
            cmc_prev_,
            gray_scaled,
            warp_matrix,
            cmc_warp_mode_,
            cmc_criteria_,
            cv::noArray(),
            1
        );
    } catch (const cv::Exception&) {
        // Keep identity warp on failure (consistent with boxmot behavior)
        warp_matrix = cv::Mat::eye(2, 3, CV_32F);
    }

    // Upscale translation back to original image size if scaled
    if (cmc_scale_ > 0.0f && cmc_scale_ < 1.0f) {
        warp_matrix.at<float>(0, 2) /= cmc_scale_;
        warp_matrix.at<float>(1, 2) /= cmc_scale_;
    }

    cmc_prev_ = gray_scaled.clone();
    return warp_matrix;
}

std::vector<TrackingResult> DeepsortProcessor::RunTracking(const cv::Mat& image, const DETECTIONS& detections) {
    std::vector<TrackingResult> results;
    
    if (!tracker_) {
        GST_WARNING("Tracker not initialized");
        return results;
    }
    
    // ECC camera motion compensation (boxmot StrongSORT behavior)
    if (use_cmc_ && !tracker_->tracks.empty()) {
        cv::Mat warp = ComputeEccWarp(image);
        tracker_->camera_update(warp);
    } else {
        // Still update internal prev frame for next call
        (void)ComputeEccWarp(image);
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
    cv::Mat work_image;
    if (image.channels() == 1) {
        cv::cvtColor(image, work_image, cv::COLOR_GRAY2RGB);
    } else {
        work_image = image;
    }

    // Resize with aspect ratio preservation (letterbox)
    float scale = std::min(static_cast<float>(input_size_) / work_image.cols,
                          static_cast<float>(input_size_) / work_image.rows);
    
    int new_width = static_cast<int>(work_image.cols * scale);
    int new_height = static_cast<int>(work_image.rows * scale);
    
    cv::Mat resized_image;
    cv::resize(work_image, resized_image, cv::Size(new_width, new_height));
    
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

std::vector<Detection> DeepsortProcessor::PostprocessDetectionCutter(lynsdk::LynData& output_data,
                                                                    const cv::Size& roi_size) {
    // Move output to CPU for processing
    lynsdk::CPUData cpu_output(model_detect_->get_outputs_size(), 1);
    output_data.read(cpu_output);

    YoloPostProcessInfo_t post_info;
    memset(&post_info, 0, sizeof(YoloPostProcessInfo_t));
    post_info.class_num = 2;
    post_info.is_pad_resize = 0;  // no padding in cutter mode
    post_info.score_threshold = conf_threshold_;
    post_info.nms_threshold = nms_threshold_;
    post_info.nms_top_k = 500;
    post_info.width = roi_size.width;
    post_info.height = roi_size.height;
    post_info.ori_width = roi_size.width;
    post_info.ori_height = roi_size.height;
    post_info.output_tensor = (void*)cpu_output.pointer();

    std::vector<::Detection> lynxi_detections = Yolov8sPostProcess(&post_info);

    std::vector<Detection> detections;
    detections.reserve(lynxi_detections.size());

    for (const auto& lyn_det : lynxi_detections) {
        cv::Rect2f bbox(lyn_det.bbox.xmin, lyn_det.bbox.ymin,
                        lyn_det.bbox.xmax - lyn_det.bbox.xmin,
                        lyn_det.bbox.ymax - lyn_det.bbox.ymin);

        std::string class_name = (lyn_det.id < static_cast<int>(class_names_.size()))
                                    ? class_names_[lyn_det.id]
                                    : "unknown";

        detections.emplace_back(bbox, lyn_det.score, lyn_det.id, class_name);
    }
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
    cv::Mat work_roi;
    if (roi.channels() == 1) {
        cv::cvtColor(roi, work_roi, cv::COLOR_GRAY2RGB);
    } else {
        work_roi = roi;
    }

    // Resize ROI to feature model input size (128x256)
    cv::Mat resized_roi;
    cv::resize(work_roi, resized_roi, cv::Size(feature_width_, feature_height_));
    if (resized_roi.channels() == 1) {
        cv::cvtColor(resized_roi, resized_roi, cv::COLOR_GRAY2RGB);
    }
    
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
        const int output_dim = static_cast<int>(model_feature_->get_outputs_size());
        const int copy_dim = std::min(k_feature_dim, output_dim);
        for (int j = 0; j < k_feature_dim; ++j) {
            feat[j] = 0.0f;
        }
        for (int j = 0; j < copy_dim; ++j) {
            feat[j] = COMMON::half2float(feature_ptr[j]);
        }
        
        // 6. L2 normalize feature (ensure cosine distance calculation accuracy)
        float norm = feat.norm();
        if (norm > 1e-12f) {
            feat /= norm;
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
    const bool is_gray = (image.channels() == 1);
    for (const auto& result : results) {
        cv::Scalar color = GetTrackColor(result.track_id, is_gray);
        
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
                   is_gray ? cv::Scalar(255) : cv::Scalar(255, 255, 255), 2);
    }
}

cv::Scalar DeepsortProcessor::GetTrackColor(int track_id, bool grayscale) {
    if (grayscale) {
        int intensity = static_cast<int>((track_id * 73) % 180 + 60);
        return cv::Scalar(intensity);
    }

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

std::vector<std::string> DeepsortProcessor::GetPrivateClassNames(){
    return {
        "airplane", "ship", 
        "car","motorcycle", "person", "bus", "train", "truck", "boat",
        "traffic light", "fire hydrant", "stop sign", "parking meter", 
        "bench", "bird", "cat", "dog", "horse"
    };
}

//==============================================================================
// Property Management Interface Implementation
//==============================================================================

PropertyDefinitions DeepsortProcessor::GetPropertyDefinitions() const {
    PropertyDefinitions definitions;
    
    // Detection model path property
    PropertyDefinition detect_model_def(DETECT_MODEL_PATH_KEY, PROPERTY_TYPE_STRING,
                                       PropertyValue("data/Net_V8_ONNX"),
                                       "Path to YOLOv8 detection model");
    definitions.emplace_back(detect_model_def);
    
    // Feature model path property
    PropertyDefinition feature_model_def(FEATURE_MODEL_PATH_KEY, PROPERTY_TYPE_STRING,
                                        PropertyValue("data/Net_REID"),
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

    // Process mode property
    PropertyDefinition process_mode_def(PROCESS_MODE_KEY, PROPERTY_TYPE_STRING,
                                        PropertyValue(std::string("resize")),
                                        "Processing mode: resize or cutter");
    definitions.emplace_back(process_mode_def);

    // Cutter stride property
    PropertyDefinition cutter_stride_def(CUTTER_STRIDE_KEY, PROPERTY_TYPE_INTEGER,
                                         PropertyValue(0),
                                         "Cutter stride (0 = auto)");
    cutter_stride_def.min_value = Optional<PropertyValue>(PropertyValue(0));
    definitions.emplace_back(cutter_stride_def);
    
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
                                                0.8f, max_age_, n_init_, ema_alpha_, mc_lambda_);
        } else if (name == NN_BUDGET_KEY) {
            nn_budget_ = value.Get<int>();
            // Recreate tracker with new budget
            tracker_ = std::make_unique<tracker>(max_cosine_distance_, nn_budget_,
                                                0.8f, max_age_, n_init_, ema_alpha_, mc_lambda_);
        } else if (name == MAX_AGE_KEY) {
            max_age_ = value.Get<int>();
            // Recreate tracker with new max age
            tracker_ = std::make_unique<tracker>(max_cosine_distance_, nn_budget_,
                                                0.8f, max_age_, n_init_, ema_alpha_, mc_lambda_);
        } else if (name == DRAW_TRACKS_KEY) {
            draw_tracks_ = value.Get<bool>();
        } else if (name == PROCESS_MODE_KEY) {
            auto mode = value.Get<std::string>();
            if (mode == "cutter") {
                use_cutter_mode_ = true;
            } else {
                use_cutter_mode_ = false;
            }
        } else if (name == CUTTER_STRIDE_KEY) {
            int stride = value.Get<int>();
            cutter_stride_ = stride > 0 ? static_cast<uint32_t>(stride) : 0u;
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
    } else if (name == PROCESS_MODE_KEY) {
        return PropertyValue(use_cutter_mode_ ? std::string("cutter") : std::string("resize"));
    } else if (name == CUTTER_STRIDE_KEY) {
        return PropertyValue(static_cast<int>(cutter_stride_));
    }
    
    // Return default string value for unknown properties
    return PropertyValue(std::string(""));
}

} // namespace msf


