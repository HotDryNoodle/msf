/* Meta-based DeepSort Processor (platform-agnostic)
 * Consumes detection/classification feature metas and outputs tracking meta.
 */

#include "deepsort_processor.hpp"
#include <gst/gst.h>
#include <algorithm>
#include <random>

#include "meta/meta_factory.hpp"
#include "../public/unit.hpp"
#include "logger/msf_logger.hpp"

DEFINE_GST_ALGORITHM_ELEMENT_WITH_PROPERTIES(
    msf::MetaDeepsortProcessor,
    "MetaDeepSortTracking",
    MetaDeepSortTracking,
    meta_deepsort_tracking,
    META_DEEPSORT_TRACKING,
    "DeepSort tracking from meta inputs",
    "Filter/Video/Tracker",
    "Meta-driven DeepSort (platform-agnostic)",
    "MSF Project");

namespace msf {

#define MAX_COSINE_DISTANCE_KEY "max-cosine-distance"
#define NN_BUDGET_KEY "nn-budget"
#define MAX_IOU_DISTANCE_KEY "max-iou-distance"
#define MAX_AGE_KEY "max-age"
#define N_INIT_KEY "n-init"
#define DRAW_TRACKS_KEY "draw-tracks"

MetaDeepsortProcessor::MetaDeepsortProcessor()
    : max_cosine_distance_(0.2f),
      nn_budget_(100),
      max_iou_distance_(0.7f),
      max_age_(30),
      n_init_(3),
      draw_tracks_(true) {
    tracker_ = std::make_unique<tracker>(max_cosine_distance_, nn_budget_, max_iou_distance_,
                                         max_age_, n_init_);
}

GstFlowReturn MetaDeepsortProcessor::ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) {
    // passthrough image
    if (gst_video_frame_copy(&out_frame, &in_frame) != TRUE) {
        FILTER_WARNING("MetaDeepsortProcessor failed to copy frame");
    }
    return ProcessFrameIp(out_frame);
}

GstFlowReturn MetaDeepsortProcessor::ProcessFrameIp(GstVideoFrame& frame) {
    if (!tracker_) {
        tracker_ = std::make_unique<tracker>(max_cosine_distance_, nn_budget_, max_iou_distance_,
                                             max_age_, n_init_);
    }

    try {
        DETECTIONS detections = BuildDetectionsFromMeta(frame.buffer);
        if (detections.empty()) {
            FILTER_DEBUG("MetaDeepsortProcessor: no detection meta found");
            return GST_FLOW_OK;
        }

        // Attach features if present
        auto cls_meta_opt = MetaFactory::GetMetaFromBuffer<MetaClsFeatureImpl>(frame.buffer);
        if (cls_meta_opt.has_value()) {
            std::vector<FEATURE> feats = BuildFeaturesFromMeta(cls_meta_opt.value());
            if (!feats.empty()) {
                const size_t use_count = std::min(detections.size(), feats.size());
FILTER_INFO("feats size:{}", feats.size());
                for (size_t i = 0; i < use_count; ++i) {
                    detections[i].feature = feats[i];
                }
                // If only one feature is provided, broadcast to all detections
                if (feats.size() == 1 && detections.size() > 1) {
                    for (size_t i = 1; i < detections.size(); ++i) {
                        detections[i].feature = feats[0];
                    }
                }
            }
        }

        tracker_->predict();
        tracker_->update(detections);
        std::vector<TrackDrawInfo> draw_infos;
        AttachTrackingMeta(frame.buffer, draw_tracks_ ? &draw_infos : nullptr);

        if (draw_tracks_ && !draw_infos.empty()) {
            cv::Mat image = util::ConvertGstFrameToMat(frame);
            DrawTrackingResults(frame, draw_infos);
        }
    } catch (const std::exception& e) {
        FILTER_ERROR("MetaDeepsortProcessor failed: %s", e.what());
        return GST_FLOW_ERROR;
    }

    return GST_FLOW_OK;
}

bool MetaDeepsortProcessor::SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) {
    out_info = in_info;
    return true;
}

DETECTIONS MetaDeepsortProcessor::BuildDetectionsFromMeta(GstBuffer* buffer) {
    DETECTIONS detections;
    auto detect_meta_opt = MetaFactory::GetMetaFromBuffer<MetaDetectImpl>(buffer);
    if (!detect_meta_opt.has_value()) {
        return detections;
    }
    const auto& detect_meta = detect_meta_opt.value();
    detections.resize(detect_meta.detects.size());
    for (size_t i = 0; i < detect_meta.detects.size(); ++i) {
        const auto& d = detect_meta.detects[i];
        auto& dst = detections[i];
        dst.tlwh[0] = d.bbox[0];
        dst.tlwh[1] = d.bbox[1];
        dst.tlwh[2] = d.bbox[2];
        dst.tlwh[3] = d.bbox[3];
        dst.confidence = d.confidence;
        dst.class_label = d.class_id;
        // feature zero init
        for (int j = 0; j < k_feature_dim; ++j) {
            dst.feature[j] = 0.0f;
        }
    }
    return detections;
}

std::vector<FEATURE> MetaDeepsortProcessor::BuildFeaturesFromMeta(const MetaClsFeatureImpl& cls_meta) {
    std::vector<FEATURE> feats;
    feats.resize(cls_meta.features.size());
    for (size_t i = 0; i < cls_meta.features.size(); ++i) {
        const auto& src = cls_meta.features[i];
        FEATURE f;
        int len = static_cast<int>(src.feature.size());
        int copy_dim = std::min(k_feature_dim, len);
        for (int j = 0; j < k_feature_dim; ++j) {
            f[j] = 0.0f;
        }
        for (int j = 0; j < copy_dim; ++j) {
            f[j] = src.feature[j];
        }
        feats[i] = f;
    }
    return feats;
}

void MetaDeepsortProcessor::AttachTrackingMeta(GstBuffer* buffer, std::vector<TrackDrawInfo>* draw) {
    MetaTrackingImpl tracking_meta;
    for (auto& tr : tracker_->tracks) {
        if (!tr.is_confirmed() || tr.time_since_update > 1) {
            continue;
        }
        auto box = tr.to_tlwh();
        tracking_meta.tracks.emplace_back(tr.track_id, box[0], box[1], box[2], box[3],
                                          1.0f, tr.class_label, "");
        if (draw) {
            draw->push_back({tr.track_id, cv::Rect2f(box[0], box[1], box[2], box[3])});
        }
    }
    tracking_meta.tracked_count = tracking_meta.tracks.size();
    if (!MetaFactory::AddMetaToBuffer(buffer, tracking_meta)) {
        FILTER_WARNING("MetaDeepsortProcessor failed to add tracking meta");
    }
}

void MetaDeepsortProcessor::DrawTrackingResults(GstVideoFrame& frame, const std::vector<TrackDrawInfo>& tracks) {
    if (tracks.empty()) {
        return;
    }
    cv::Mat image = util::ConvertGstFrameToMat(frame);
    for (const auto& t : tracks) {
        cv::Scalar color = GetTrackColor(t.track_id);
        cv::rectangle(image, t.bbox, color, 2);
        std::string label = "ID:" + std::to_string(t.track_id);
        int baseline = 0;
        cv::Size sz = cv::getTextSize(label, cv::FONT_HERSHEY_SIMPLEX, 0.6, 2, &baseline);
        cv::Point org(t.bbox.x, std::max(0.f, t.bbox.y - 5.f));
        cv::rectangle(image,
                      cv::Point(org.x, org.y - sz.height - 4),
                      cv::Point(org.x + sz.width, org.y + baseline),
                      color, cv::FILLED);
        cv::putText(image, label, org, cv::FONT_HERSHEY_SIMPLEX, 0.6, cv::Scalar(255, 255, 255), 2);
    }
}

cv::Scalar MetaDeepsortProcessor::GetTrackColor(int track_id) {
    static std::vector<cv::Scalar> colors;
    if (colors.empty()) {
        std::mt19937 gen(42);
        std::uniform_int_distribution<> dis(0, 255);
        for (int i = 0; i < 100; ++i) {
            colors.emplace_back(dis(gen), dis(gen), dis(gen));
        }
    }
    return colors[track_id % colors.size()];
}

PropertyDefinitions MetaDeepsortProcessor::GetPropertyDefinitions() const {
    PropertyDefinitions definitions;
    definitions.emplace_back(MAX_COSINE_DISTANCE_KEY, PROPERTY_TYPE_FLOAT,
                             PropertyValue(max_cosine_distance_),
                             "Maximum cosine distance for matching");
    definitions.emplace_back(NN_BUDGET_KEY, PROPERTY_TYPE_INTEGER,
                             PropertyValue(nn_budget_), "Feature budget per track");
    definitions.emplace_back(MAX_IOU_DISTANCE_KEY, PROPERTY_TYPE_FLOAT,
                             PropertyValue(max_iou_distance_), "Maximum IOU distance");
    definitions.emplace_back(MAX_AGE_KEY, PROPERTY_TYPE_INTEGER,
                             PropertyValue(max_age_), "Maximum age without updates");
    definitions.emplace_back(N_INIT_KEY, PROPERTY_TYPE_INTEGER,
                             PropertyValue(n_init_), "Consecutive hits to confirm");
    definitions.emplace_back(DRAW_TRACKS_KEY, PROPERTY_TYPE_BOOLEAN,
                             PropertyValue(draw_tracks_), "Draw tracking boxes and IDs");
    return definitions;
}

bool MetaDeepsortProcessor::SetProperty(const std::string& name, const PropertyValue& value) {
    if (name == MAX_COSINE_DISTANCE_KEY) {
        max_cosine_distance_ = value.Get<float>();
    } else if (name == NN_BUDGET_KEY) {
        nn_budget_ = value.Get<int>();
    } else if (name == MAX_IOU_DISTANCE_KEY) {
        max_iou_distance_ = value.Get<float>();
    } else if (name == MAX_AGE_KEY) {
        max_age_ = value.Get<int>();
    } else if (name == N_INIT_KEY) {
        n_init_ = value.Get<int>();
    } else if (name == DRAW_TRACKS_KEY) {
        draw_tracks_ = value.Get<bool>();
    } else {
        return false;
    }
    tracker_ = std::make_unique<tracker>(max_cosine_distance_, nn_budget_, max_iou_distance_,
                                         max_age_, n_init_);
    return true;
}

PropertyValue MetaDeepsortProcessor::GetProperty(const std::string& name) const {
    if (name == MAX_COSINE_DISTANCE_KEY) {
        return PropertyValue(max_cosine_distance_);
    }
    if (name == NN_BUDGET_KEY) {
        return PropertyValue(nn_budget_);
    }
    if (name == MAX_IOU_DISTANCE_KEY) {
        return PropertyValue(max_iou_distance_);
    }
    if (name == MAX_AGE_KEY) {
        return PropertyValue(max_age_);
    }
    if (name == N_INIT_KEY) {
        return PropertyValue(n_init_);
    }
    if (name == DRAW_TRACKS_KEY) {
        return PropertyValue(draw_tracks_);
    }
    return PropertyValue("");
}

} // namespace msf


