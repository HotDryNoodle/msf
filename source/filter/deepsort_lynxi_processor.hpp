/* MSF DeepSort Processor - Multi-Object Tracking Algorithm
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef __DEEPSORT_MPS_PROCESSOR_HPP__
#define __DEEPSORT_MPS_PROCESSOR_HPP__

#include "algorithm_processor.hpp"
#include "algorithm_element.hpp"
#include "algorithm_factory.hpp"
#include <opencv2/opencv.hpp>
#include <string>
#include <vector>
#include <memory>
#include <cstdint>

// DeepSort headers
#include "lynsdk.hpp"
#include "tracker.h"
#include "model.h"

// Lynxi SDK headers
#include "environment.h"
#include "func.h"

namespace msf {

// Detection result structure (YOLOv8 output)
struct Detection {
    cv::Rect2f bbox;        // Bounding box (x, y, width, height)
    float confidence;       // Confidence score
    int class_id;          // Class ID
    std::string class_name; // Class name

    Detection() = default;
    Detection(const cv::Rect2f& bbox, float confidence, int class_id,
              const std::string& class_name = "")
        : bbox(bbox), confidence(confidence), class_id(class_id),
          class_name(class_name) {}
};

// Tracking result structure (DeepSort output)
struct TrackingResult {
    int track_id;          // Track ID assigned by DeepSort
    cv::Rect2f bbox;       // Tracked bounding box
    float confidence;      // Detection confidence
    int class_id;          // Object class ID
    std::string class_name; // Object class name

    TrackingResult() : track_id(-1), confidence(0.0f), class_id(-1) {}
    TrackingResult(int track_id, const cv::Rect2f& bbox, float confidence,
                   int class_id, const std::string& class_name = "")
        : track_id(track_id), bbox(bbox), confidence(confidence),
          class_id(class_id), class_name(class_name) {}
};

// DeepSort Multi-Object Tracking Processor
class DeepsortProcessor : public IAlgorithmProcessor {
public:
    DeepsortProcessor();
    virtual ~DeepsortProcessor();
    
    // IAlgorithmProcessor interface implementation
    GstFlowReturn ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) override;
    void UpdateMeta(RsImageMeta& meta) override;
    bool SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) override;
    
    // Property management methods
    PropertyDefinitions GetPropertyDefinitions() const override;
    bool SetProperty(const std::string& name, const PropertyValue& value) override;
    PropertyValue GetProperty(const std::string& name) const override;
    
protected:
    // Video info accessors
    const GstVideoInfo& GetInputInfo() const { return input_info_; }
    const GstVideoInfo& GetOutputInfo() const { return output_info_; }

private:
    // Algorithm parameters
    std::string detect_model_path_;      // YOLOv8 detection model path
    std::string feature_model_path_;     // Feature extraction model path
    lynsdk::Model* model_detect_ = nullptr;// default YOLOv8 detection model
    lynsdk::Model* model_feature_ = nullptr;
    int input_size_;                     // Detection model input size
    int feature_height_;                 // Feature model input height
    int feature_width_;                  // Feature model input width
    float conf_threshold_;               // Detection confidence threshold
    float nms_threshold_;                // NMS threshold
    float max_cosine_distance_;          // DeepSort cosine distance threshold
    int nn_budget_;                      // Feature budget for DeepSort
    int max_age_;                        // Maximum tracking frames
    int n_init_;                         // Number of frames to confirm track
    bool draw_tracks_;                   // Draw tracking results
    
    // Statistics
    uint64_t tracked_objects_;
    uint64_t processed_frames_;
    
    // Video info
    GstVideoInfo input_info_;
    GstVideoInfo output_info_;
    
    // Model components
    std::unique_ptr<tracker> tracker_;           // DeepSort tracker
    int64_t tracker_id_;                         // Tracker ID
    std::vector<std::string> class_names_;       // COCO class names
    bool models_initialized_;                    // Models initialization flag
    
    // Lynxi hardware acceleration components
    uint32_t device_id_;                         // Lynxi device ID
    lynsdk::Stream* send_stream_detect_;         // Detection model send stream
    lynsdk::Stream* recv_stream_detect_;         // Detection model receive stream
    lynsdk::Stream* send_stream_feature_;        // Feature model send stream
    lynsdk::Stream* recv_stream_feature_;        // Feature model receive stream
    
    // Core algorithm methods (three-stage processing)
    bool InitializeModels();
    std::vector<Detection> RunDetection(const cv::Mat& image);
    DETECTIONS ExtractFeaturesAndConvert(const cv::Mat& image, 
                                         const std::vector<Detection>& detections);
    std::vector<TrackingResult> RunTracking(const DETECTIONS& detections);
     
    // Helper methods - Detection (YOLOv8)
    void PreprocessForDetection(const cv::Mat& image, lynsdk::LynData& input_data);
    std::vector<Detection> PostprocessDetection(lynsdk::LynData& output_data, 
                                               const cv::Size& original_size);
    void ApplyNms(std::vector<Detection>& detections);
    float CalculateIou(const cv::Rect2f& box1, const cv::Rect2f& box2);
    
    // Helper methods - Feature extraction
    std::vector<cv::Mat> ExtractROIs(const cv::Mat& image, 
                                     const std::vector<Detection>& detections);
    void PreprocessROIForFeature(const cv::Mat& roi, lynsdk::LynData& input_data);
    std::vector<FEATURE> ExtractFeatures(const cv::Mat& image,
                                        const std::vector<Detection>& detections);
    
    // Helper methods - Visualization
    void DrawTrackingResults(cv::Mat& image, 
                            const std::vector<TrackingResult>& results);
    cv::Scalar GetTrackColor(int track_id);
    
    // Helper methods - Utils
    void ResetStatistics();
    std::vector<std::string> GetCocoClassNames();
};

} // namespace msf

#endif /* __DEEPSORT_MPS_PROCESSOR_HPP__ */


