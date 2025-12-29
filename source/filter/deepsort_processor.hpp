/* MSF Meta-based DeepSort Processor (platform-agnostic) */

#ifndef __DEEPSORT_PROCESSOR_HPP__
#define __DEEPSORT_PROCESSOR_HPP__

#include "algorithm_processor.hpp"
#include "algorithm_element.hpp"
#include "model.h"
#include "tracker.h"
#include "kalmanfilter.h"
#include "dataType.h"

#include "meta/meta_detect.hpp"
#include "meta/meta_cls_feature.hpp"
#include "meta/meta_tracking_impl.hpp"
#include "meta/meta_factory.hpp"

#include <opencv2/opencv.hpp>
#include <memory>

namespace msf {

struct TrackDrawInfo {
    int track_id;
    cv::Rect2f bbox;
};

class MetaDeepsortProcessor : public IAlgorithmProcessor {
public:
    MetaDeepsortProcessor();
    ~MetaDeepsortProcessor() override = default;

    GstFlowReturn ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) override;
    bool SupportsInPlace() const override { return true; }
    GstFlowReturn ProcessFrameIp(GstVideoFrame& frame) override;
    bool SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) override;

    // Property management
    PropertyDefinitions GetPropertyDefinitions() const override;
    bool SetProperty(const std::string& name, const PropertyValue& value) override;
    PropertyValue GetProperty(const std::string& name) const override;

private:
    DETECTIONS BuildDetectionsFromMeta(GstBuffer* buffer);
    void AttachTrackingMeta(GstBuffer* buffer, std::vector<TrackDrawInfo>* draw = nullptr);
    std::vector<FEATURE> BuildFeaturesFromMeta(const MetaClsFeatureImpl& cls_meta);
    void DrawTrackingResults(GstVideoFrame& frame, const std::vector<TrackDrawInfo>& tracks);
    cv::Scalar GetTrackColor(int track_id);

private:
    std::unique_ptr<tracker> tracker_;
    float max_cosine_distance_;
    int nn_budget_;
    float max_iou_distance_;
    int max_age_;
    int n_init_;
    bool draw_tracks_;
};

} // namespace msf

#endif // __DEEPSORT_PROCESSOR_HPP__


