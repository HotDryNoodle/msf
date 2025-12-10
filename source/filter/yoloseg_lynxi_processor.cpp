/* MSF YOLOv8-Seg Lynxi Processor Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "yoloseg_lynxi_processor.hpp"

#include <gst/gst.h>
#include <gst/video/video.h>

#include <algorithm>
#include <cmath>
#include <numeric>

#include "typeConv.h"
#include "unit.hpp"

// 注册 GStreamer 元素
DEFINE_GST_ALGORITHM_ELEMENT_WITH_PROPERTIES(
    msf::YoloSegLynxiProcessor,
    "YoloSegLynxi",
    YoloSegLynxi,
    yoloseg_lynxi,
    YOLOSEG_LYNXI,
    "YOLOv8 Segmentation (Lynxi)",
    "Filter/Video/Segmentor",
    "YOLOv8 segmentation with Lynxi acceleration",
    "MSF Project");

namespace msf {

namespace {

const std::vector<cv::Scalar> kPalette = {
    {255, 0, 0},   {0, 255, 0},   {0, 0, 255},   {255, 255, 0},
    {255, 0, 255}, {0, 255, 255}, {128, 0, 0},   {0, 128, 0},
    {0, 0, 128},   {128, 128, 0}, {128, 0, 128}, {0, 128, 128},
    {255, 128, 0}, {128, 255, 0}, {0, 128, 255}, {255, 0, 128}};

}  // namespace

// 构造函数
YoloSegLynxiProcessor::YoloSegLynxiProcessor()
    : model_path_("data/yolov8n-seg_lynxi"),
      input_size_(640),
      conf_threshold_(0.25F),
      nms_threshold_(0.45F),
      device_id_(0),
      effect_mode_(SegEffectMode::ShowMask),
      model_initialized_(false),
      allow_in_place_(true),
      model_(nullptr),
      send_stream_(nullptr),
      recv_stream_(nullptr) {
    class_names_ = GetCocoClassNames();
}

// 析构函数
YoloSegLynxiProcessor::~YoloSegLynxiProcessor() { Close(); }

// 处理单帧（非就地）
GstFlowReturn YoloSegLynxiProcessor::ProcessFrame(GstVideoFrame& in_frame,
                                                  GstVideoFrame& out_frame) {
    if (!model_initialized_ && !InitializeModel()) { return GST_FLOW_ERROR; }

    try {
        cv::Mat input_image = ConvertGstFrameToBgr(in_frame);

        lynsdk::LynData input_data(model_->get_inputs_size(), 1);
        PreprocessResult prep = PreprocessImage(input_image, input_data);

        lynsdk::LynData output_data(model_->get_outputs_size(), 1);

        Environment::GetInstance()->setContext(device_id_);
        model_->predict(*send_stream_, *recv_stream_, input_data, output_data);
        send_stream_->wait();
        recv_stream_->wait();

        auto detections = PostprocessOutput(output_data, prep);

        cv::Mat output_mat;
        if (effect_mode_ == SegEffectMode::ShowMask) {
            output_mat = ComposeShowMask(input_image, detections);
        }
        else {
            cv::Mat combined =
                BuildCombinedMask(input_image.size(), detections);
            if (effect_mode_ == SegEffectMode::AddMaskInv) {
                cv::bitwise_not(combined, combined);
            }
            cv::bitwise_and(input_image, input_image, output_mat, combined);
        }

        ConvertMatToGstFrame(output_mat, out_frame);
    } catch (const std::exception& e) {
        GST_ERROR("YoloSegLynxi processing failed: %s", e.what());
        return GST_FLOW_ERROR;
    }

    return GST_FLOW_OK;
}

// 就地处理单帧
GstFlowReturn YoloSegLynxiProcessor::ProcessFrameIp(GstVideoFrame& frame) {
    if (!allow_in_place_) { return GST_FLOW_NOT_SUPPORTED; }
    if (!model_initialized_ && !InitializeModel()) { return GST_FLOW_ERROR; }

    try {
        cv::Mat input_image = ConvertGstFrameToBgr(frame);

        lynsdk::LynData input_data(model_->get_inputs_size(), 1);
        PreprocessResult prep = PreprocessImage(input_image, input_data);

        lynsdk::LynData output_data(model_->get_outputs_size(), 1);

        Environment::GetInstance()->setContext(device_id_);
        model_->predict(*send_stream_, *recv_stream_, input_data, output_data);
        send_stream_->wait();
        recv_stream_->wait();

        auto detections = PostprocessOutput(output_data, prep);

        cv::Mat output_mat;
        if (effect_mode_ == SegEffectMode::ShowMask) {
            output_mat = ComposeShowMask(input_image, detections);
        }
        else {
            cv::Mat combined =
                BuildCombinedMask(input_image.size(), detections);
            if (effect_mode_ == SegEffectMode::AddMaskInv) {
                cv::bitwise_not(combined, combined);
            }
            cv::bitwise_and(input_image, input_image, output_mat, combined);
        }

        ConvertMatToGstFrame(output_mat, frame);
    } catch (const std::exception& e) {
        GST_ERROR("YoloSegLynxi in-place processing failed: %s", e.what());
        return GST_FLOW_ERROR;
    }

    return GST_FLOW_OK;
}

// 配置输入输出信息
bool YoloSegLynxiProcessor::SetInfo(GstVideoInfo& in_info,
                                    GstVideoInfo& out_info) {
    GstVideoFormat in_format = GST_VIDEO_INFO_FORMAT(&in_info);
    out_info                 = in_info;
    allow_in_place_          = false;

    if (effect_mode_ == SegEffectMode::ShowMask) {
        if (in_format == GST_VIDEO_FORMAT_RGB) {
            allow_in_place_ = true;
            return true;
        }
        // 输出固定为RGB
        if (!gst_video_info_set_format(&out_info, GST_VIDEO_FORMAT_RGB,
                                       GST_VIDEO_INFO_WIDTH(&in_info),
                                       GST_VIDEO_INFO_HEIGHT(&in_info))) {
            return false;
        }
        allow_in_place_ = false;
        return true;
    }

    // add-mask系列保持原格式（需要三通道）
    if (in_format == GST_VIDEO_FORMAT_RGB ||
        in_format == GST_VIDEO_FORMAT_BGR) {
        allow_in_place_ = true;
        return true;
    }

    GST_WARNING("Unsupported input format for YoloSegLynxi: %s",
                gst_video_format_to_string(in_format));
    return false;
}

// 属性定义
PropertyDefinitions YoloSegLynxiProcessor::GetPropertyDefinitions() const {
    PropertyDefinitions defs;

    PropertyDefinition model_path_def(
        "model-path", PROPERTY_TYPE_STRING,
        PropertyValue("data/yolov8n-seg_lynxi"),
        "Path to Lynxi YOLOv8-seg model directory");
    defs.emplace_back(model_path_def);

    PropertyDefinition input_size_def("input-size", PROPERTY_TYPE_INTEGER,
                                      PropertyValue(640),
                                      "Model input size (square)");
    input_size_def.min_value = Optional<PropertyValue>(PropertyValue(320));
    input_size_def.max_value = Optional<PropertyValue>(PropertyValue(1280));
    defs.emplace_back(input_size_def);

    PropertyDefinition conf_def("confidence-threshold", PROPERTY_TYPE_FLOAT,
                                PropertyValue(0.25F),
                                "Detection confidence threshold");
    conf_def.min_value = Optional<PropertyValue>(PropertyValue(0.0F));
    conf_def.max_value = Optional<PropertyValue>(PropertyValue(1.0F));
    defs.emplace_back(conf_def);

    PropertyDefinition nms_def("nms-threshold", PROPERTY_TYPE_FLOAT,
                               PropertyValue(0.45F), "NMS IoU threshold");
    nms_def.min_value = Optional<PropertyValue>(PropertyValue(0.0F));
    nms_def.max_value = Optional<PropertyValue>(PropertyValue(1.0F));
    defs.emplace_back(nms_def);

    PropertyDefinition device_def("device-id", PROPERTY_TYPE_INTEGER,
                                  PropertyValue(0), "Lynxi device id");
    device_def.min_value = Optional<PropertyValue>(PropertyValue(0));
    defs.emplace_back(device_def);

    PropertyDefinition effect_def(
        "effect", PROPERTY_TYPE_STRING, PropertyValue("show-mask"),
        "Mask effect: show-mask | add-mask | add-mask-inv");
    defs.emplace_back(effect_def);

    return defs;
}

// 设置属性
bool YoloSegLynxiProcessor::SetProperty(const std::string&   name,
                                        const PropertyValue& value) {
    if (name == "model-path") {
        model_path_        = value.Get<std::string>();
        model_initialized_ = false;
    }
    else if (name == "input-size") {
        input_size_        = value.Get<int>();
        model_initialized_ = false;
    }
    else if (name == "confidence-threshold") {
        conf_threshold_ = value.Get<float>();
    }
    else if (name == "nms-threshold") {
        nms_threshold_ = value.Get<float>();
    }
    else if (name == "device-id") {
        device_id_         = static_cast<uint32_t>(value.Get<int>());
        model_initialized_ = false;
    }
    else if (name == "effect") {
        effect_mode_ = ParseEffect(value.Get<std::string>());
    }
    else {
        GST_WARNING("Unknown property: %s", name.c_str());
        return false;
    }
    return true;
}

// 获取属性
PropertyValue YoloSegLynxiProcessor::GetProperty(
    const std::string& name) const {
    if (name == "model-path") return PropertyValue(model_path_);
    if (name == "input-size") return PropertyValue(input_size_);
    if (name == "confidence-threshold") return PropertyValue(conf_threshold_);
    if (name == "nms-threshold") return PropertyValue(nms_threshold_);
    if (name == "device-id") return PropertyValue(static_cast<int>(device_id_));
    if (name == "effect") return PropertyValue(EffectToString(effect_mode_));
    return PropertyValue(std::string(""));
}

// 初始化模型
bool YoloSegLynxiProcessor::InitializeModel() {
    try {
        Close();

        GST_INFO("Initializing YoloSeg Lynxi model on device %u", device_id_);
        Environment::GetInstance()->createContext(
            device_id_, [this](lynStream_t stream, ErrorMsg&& msg) {
                GST_ERROR(
                    "Lynxi stream error on device %u (ptr:%p): %s module=%s "
                    "code=%d func=%s",
                    device_id_, stream, msg.err_msg.c_str(),
                    msg.err_module.c_str(), msg.err_code,
                    msg.err_function.c_str());
            });
        Environment::GetInstance()->setContext(device_id_);

        model_ = new lynsdk::Model(model_path_);
        auto desc = model_->get_model_desc();
        if (!desc.input.empty() && desc.input[0].dims.size() >= 3) {
            input_size_ = static_cast<int>(desc.input[0].dims[2]);
        }

        send_stream_ = new lynsdk::Stream();
        recv_stream_ = new lynsdk::Stream();

        model_initialized_ = true;
        return true;
    } catch (const std::exception& e) {
        GST_ERROR("Failed to initialize YoloSeg Lynxi model: %s", e.what());
        Close();
        return false;
    }
}

// 清理资源
void YoloSegLynxiProcessor::Close() {
    Environment::GetInstance()->setContext(device_id_);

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
    if (model_) {
        delete model_;
        model_ = nullptr;
    }
    Environment::GetInstance()->destroyContext(device_id_);
    model_initialized_ = false;
}

// 将Gst帧转换为BGR Mat
cv::Mat YoloSegLynxiProcessor::ConvertGstFrameToBgr(GstVideoFrame& frame) {
    GstVideoFormat format = GST_VIDEO_FRAME_FORMAT(&frame);
    int            width  = GST_VIDEO_FRAME_WIDTH(&frame);
    int            height = GST_VIDEO_FRAME_HEIGHT(&frame);

    cv::Mat result;
    switch (format) {
        case GST_VIDEO_FORMAT_RGB: {
            cv::Mat rgb_mat(height, width, CV_8UC3,
                            GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                            GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
            cv::cvtColor(rgb_mat, result, cv::COLOR_RGB2BGR);
            break;
        }
        case GST_VIDEO_FORMAT_BGR: {
            result = cv::Mat(height, width, CV_8UC3,
                             GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                             GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0))
                         .clone();
            break;
        }
        default:
            GST_ERROR("Unsupported format for YoloSegLynxi: %s",
                      gst_video_format_to_string(format));
            result = cv::Mat::zeros(height, width, CV_8UC3);
            break;
    }
    return result;
}

// 将Mat写回Gst帧
void YoloSegLynxiProcessor::ConvertMatToGstFrame(const cv::Mat& mat,
                                                 GstVideoFrame& frame) {
    GstVideoFormat format = GST_VIDEO_FRAME_FORMAT(&frame);
    int            width  = GST_VIDEO_FRAME_WIDTH(&frame);
    int            height = GST_VIDEO_FRAME_HEIGHT(&frame);

    if (mat.cols != width || mat.rows != height) {
        GST_WARNING("Mat size mismatch: expected %dx%d, got %dx%d", width,
                    height, mat.cols, mat.rows);
    }

    switch (format) {
        case GST_VIDEO_FORMAT_RGB: {
            cv::Mat rgb_mat;
            cv::cvtColor(mat, rgb_mat, cv::COLOR_BGR2RGB);
            cv::Mat dst(height, width, CV_8UC3,
                        GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                        GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
            rgb_mat.copyTo(dst);
            break;
        }
        case GST_VIDEO_FORMAT_BGR: {
            cv::Mat dst(height, width, CV_8UC3,
                        GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                        GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
            mat.copyTo(dst);
            break;
        }
        default:
            GST_WARNING("Unsupported output format: %s",
                        gst_video_format_to_string(format));
            break;
    }
}

// 图像预处理
YoloSegLynxiProcessor::PreprocessResult YoloSegLynxiProcessor::PreprocessImage(
    const cv::Mat& image, lynsdk::LynData& input_data) {
    PreprocessResult prep;
    prep.original_size = image.size();

    float scale_w =
        static_cast<float>(input_size_) / static_cast<float>(image.cols);
    float scale_h =
        static_cast<float>(input_size_) / static_cast<float>(image.rows);
    prep.scale = std::min(scale_w, scale_h);

    int new_w     = static_cast<int>(image.cols * prep.scale);
    int new_h     = static_cast<int>(image.rows * prep.scale);
    prep.new_size = cv::Size(new_w, new_h);

    prep.pad_x = (input_size_ - new_w) / 2;
    prep.pad_y = (input_size_ - new_h) / 2;

    cv::Mat resized;
    cv::resize(image, resized, prep.new_size);

    cv::Mat padded(input_size_, input_size_, CV_8UC3, cv::Scalar(114, 114, 114));
    resized.copyTo(padded(cv::Rect(prep.pad_x, prep.pad_y, prep.new_size.width,
                                   prep.new_size.height)));

    size_t expected = static_cast<size_t>(input_size_ * input_size_ * 3);
    if (input_data.get_size() < expected) {
        GST_WARNING("Input buffer size (%zu) smaller than image bytes (%zu)",
                    input_data.get_size(), expected);
    }
    lynMemcpy(input_data.pointer(), padded.ptr(), expected, ClientToServer);

    return prep;
}

// 输出后处理
std::vector<SegmentationResult> YoloSegLynxiProcessor::PostprocessOutput(
    const lynsdk::LynData& output_data, const PreprocessResult& prep) {
    std::vector<SegmentationResult> results;

    lynsdk::CPUData cpu_output(model_->get_outputs_size(), 1);
    output_data.read(cpu_output);

    auto desc = model_->get_model_desc();
    if (desc.output.empty()) {
        GST_ERROR("YoloSegLynxi output descriptor is empty");
        return results;
    }

    const auto& det_desc  = desc.output[0];
    size_t      det_bytes = det_desc.data_size;
    size_t      det_elems = det_bytes / sizeof(int16_t);

    if (det_elems < 116) {
        GST_ERROR("Detection output too small: %zu elements", det_elems);
        return results;
    }

    const int16_t* det_ptr = cpu_output.pointer<int16_t>();
    std::vector<float> det_data(det_elems, 0.0F);
    for (size_t i = 0; i < det_elems; ++i) {
        det_data[i] = COMMON::half2float(det_ptr[i]);
    }

    std::vector<float> proto_data;
    int                proto_h = 0;
    int                proto_w = 0;
    if (desc.output.size() > 1) {
        const auto& proto_desc = desc.output[1];
        size_t      proto_bytes = proto_desc.data_size;
        size_t      proto_elems = proto_bytes / sizeof(int16_t);
        if (proto_elems > 0) {
            proto_data.resize(proto_elems);
            const int16_t* proto_ptr =
                cpu_output.pointer<int16_t>(0,
                                            static_cast<size_t>(det_bytes /
                                                                sizeof(int16_t)));
            for (size_t i = 0; i < proto_elems; ++i) {
                proto_data[i] = COMMON::half2float(proto_ptr[i]);
            }

            if (proto_desc.dims.size() >= 3) {
                proto_h =
                    static_cast<int>(proto_desc.dims[proto_desc.dims.size() - 2]);
                proto_w =
                    static_cast<int>(proto_desc.dims[proto_desc.dims.size() - 1]);
            }
        }
    }

    size_t props_dim =
        (det_desc.dims.size() >= 2) ? det_desc.dims[1] : static_cast<size_t>(0);
    if (props_dim == 0) {
        GST_ERROR("Invalid props dimension from model descriptor");
        return results;
    }

    int num_classes =
        static_cast<int>(props_dim) - 4 - 32;  // 4 bbox + 32 mask coeff
    if (num_classes <= 0) {
        GST_ERROR("Invalid class count derived from props_dim=%zu", props_dim);
        return results;
    }

    size_t num_preds = (det_desc.dims.size() >= 3 && det_desc.dims[2] > 0)
                           ? det_desc.dims[2]
                           : det_elems / props_dim;

    const int16_t* det_ptr = cpu_output.pointer<int16_t>();

    struct Candidate {
        cv::Rect2f bbox;
        float      confidence;
        int        class_id;
        size_t     index;
    };

    std::vector<Candidate> candidates;
    candidates.reserve(num_preds);

    // step1: 置信度筛选
    for (size_t i = 0; i < num_preds; ++i) {
        size_t base = i * props_dim;
        if (base + props_dim > det_elems) break;

        auto half_at = [&](size_t offset) -> float {
            return COMMON::half2float(det_ptr[base + offset]);
        };

        float cx = half_at(0);
        float cy = half_at(1);
        float w  = half_at(2);
        float h  = half_at(3);

        float max_conf = 0.0F;
        int   class_id = -1;
        for (int c = 0; c < num_classes; ++c) {
            float conf = half_at(static_cast<size_t>(4 + c));
            if (conf > max_conf) {
                max_conf = conf;
                class_id = c;
            }
        }
        if (max_conf < conf_threshold_ || class_id < 0) { continue; }

        float x = cx - w / 2.0F;
        float y = cy - h / 2.0F;

        float scale = prep.scale;
        float pad_x = static_cast<float>(prep.pad_x);
        float pad_y = static_cast<float>(prep.pad_y);

        x = (x - pad_x) / scale;
        y = (y - pad_y) / scale;
        w = w / scale;
        h = h / scale;

        x = std::max(0.0F,
                     std::min(x, static_cast<float>(prep.original_size.width)));
        y = std::max(
            0.0F, std::min(y, static_cast<float>(prep.original_size.height)));
        w = std::min(w, static_cast<float>(prep.original_size.width) - x);
        h = std::min(h, static_cast<float>(prep.original_size.height) - y);

        cv::Rect2f bbox(x, y, w, h);
        candidates.push_back({bbox, max_conf, class_id, i});
    }

    // step2: NMS
    std::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) {
                  return a.confidence > b.confidence;
              });
    std::vector<bool> suppressed(candidates.size(), false);
    std::vector<size_t> keep_indices;
    keep_indices.reserve(candidates.size());

    for (size_t i = 0; i < candidates.size(); ++i) {
        if (suppressed[i]) continue;
        keep_indices.push_back(i);
        for (size_t j = i + 1; j < candidates.size(); ++j) {
            if (suppressed[j]) continue;
            if (candidates[i].class_id != candidates[j].class_id) continue;
            float iou = CalculateIou(candidates[i].bbox, candidates[j].bbox);
            if (iou > nms_threshold_) suppressed[j] = true;
        }
    }

    // step3: 生成 mask 并返回结果
    for (size_t idx : keep_indices) {
        const auto& cand      = candidates[idx];
        size_t      base      = cand.index * props_dim;
        size_t      mask_base = base + 4 + static_cast<size_t>(num_classes);
        std::vector<float> mask_coeffs(32, 0.0F);
        for (size_t m = 0; m < 32; ++m) {
            mask_coeffs[m] = COMMON::half2float(det_ptr[mask_base + m]);
        }

        SegmentationResult det{cand.bbox, cand.confidence, cand.class_id,
                               cv::Mat()};
        det.mask = GenerateMask(proto_data, mask_coeffs, det, prep, proto_w,
                                proto_h);
        results.emplace_back(std::move(det));
    }

    return results;
}

// 生成单实例掩码
cv::Mat YoloSegLynxiProcessor::GenerateMask(
    const std::vector<float>& proto_masks,
    const std::vector<float>& mask_coeffs, const SegmentationResult& det,
    const PreprocessResult& prep, int proto_width, int proto_height) {
    if (proto_masks.empty()) {
        cv::Mat  mask(prep.original_size.height, prep.original_size.width,
                      CV_8UC1, cv::Scalar(0));
        cv::Rect roi =
            det.bbox &
            cv::Rect2f(0, 0, static_cast<float>(prep.original_size.width),
                       static_cast<float>(prep.original_size.height));
        if (roi.width > 0 && roi.height > 0) {
            cv::rectangle(mask, roi, cv::Scalar(255), cv::FILLED);
        }
        return mask;
    }

    // 推断 proto 尺寸
    int    inferred_w = proto_width;
    int    inferred_h = proto_height;
    size_t pixels     = 0;

    if (proto_width > 0 && proto_height > 0) {
        pixels = static_cast<size_t>(proto_width * proto_height);
    }
    else {
        int side = static_cast<int>(std::sqrt(
            static_cast<double>(proto_masks.size() / mask_coeffs.size())));
        pixels = static_cast<size_t>(side * side);
        inferred_w = side;
        inferred_h = side;
    }

    if (pixels == 0) {
        return cv::Mat(prep.original_size.height, prep.original_size.width,
                       CV_8UC1, cv::Scalar(0));
    }

    size_t proto_channels =
        proto_masks.size() / (pixels == 0 ? 1 : pixels);
    size_t use_channels = std::min(mask_coeffs.size(), proto_channels);

    std::vector<float> combined(pixels, 0.0F);
    for (size_t c = 0; c < use_channels; ++c) {
        const float coeff = mask_coeffs[c];
        const float* proto_ptr = proto_masks.data() + c * pixels;
        for (size_t i = 0; i < pixels; ++i) {
            combined[i] += coeff * proto_ptr[i];
        }
    }

    int target_h = inferred_h > 0 ? inferred_h
                                  : static_cast<int>(std::sqrt(
                                        static_cast<double>(pixels)));
    int target_w =
        inferred_w > 0 ? inferred_w : static_cast<int>(pixels / target_h);

    cv::Mat mask_mat(1, static_cast<int>(pixels), CV_32F, combined.data());
    cv::Mat mask_plane;
    cv::exp(-mask_mat, mask_plane);
    mask_plane = 1.0 / (1.0 + mask_plane);
    mask_plane = mask_plane.reshape(1, target_h);

    cv::Mat mask_resized;
    cv::resize(mask_plane, mask_resized, cv::Size(input_size_, input_size_), 0,
               0, cv::INTER_LINEAR);

    cv::Rect valid_roi(prep.pad_x, prep.pad_y, prep.new_size.width,
                       prep.new_size.height);
    valid_roi &= cv::Rect(0, 0, input_size_, input_size_);
    cv::Mat cropped = mask_resized(valid_roi).clone();

    cv::Mat mask_original;
    cv::resize(cropped, mask_original, prep.original_size, 0, 0,
               cv::INTER_LINEAR);

    cv::Mat binary;
    cv::threshold(mask_original, binary, 0.5, 255.0, cv::THRESH_BINARY);
    binary.convertTo(binary, CV_8UC1);
    return binary;
}

// 组合显示效果
cv::Mat YoloSegLynxiProcessor::ComposeShowMask(
    const cv::Mat& base, const std::vector<SegmentationResult>& detections) {
    cv::Mat overlay = cv::Mat::zeros(base.size(), base.type());
    for (size_t i = 0; i < detections.size(); ++i) {
        if (detections[i].mask.empty()) continue;
        cv::Scalar color = kPalette[detections[i].class_id % kPalette.size()];
        overlay.setTo(color, detections[i].mask);
    }

    double  alpha = 0.5;
    cv::Mat blended;
    cv::addWeighted(base, 1.0 - alpha, overlay, alpha, 0.0, blended);
    return blended;
}

// 聚合掩码
cv::Mat YoloSegLynxiProcessor::BuildCombinedMask(
    const cv::Size& size, const std::vector<SegmentationResult>& detections) {
    cv::Mat combined = cv::Mat::zeros(size, CV_8UC1);
    for (const auto& det : detections) {
        if (det.mask.empty()) continue;
        cv::bitwise_or(combined, det.mask, combined);
    }
    return combined;
}

// 解析 effect 属性
SegEffectMode YoloSegLynxiProcessor::ParseEffect(
    const std::string& effect_str) const {
    if (effect_str == "add-mask") return SegEffectMode::AddMask;
    if (effect_str == "add-mask-inv") return SegEffectMode::AddMaskInv;
    return SegEffectMode::ShowMask;
}

// effect 转字符串
std::string YoloSegLynxiProcessor::EffectToString(SegEffectMode mode) const {
    switch (mode) {
        case SegEffectMode::AddMask:
            return "add-mask";
        case SegEffectMode::AddMaskInv:
            return "add-mask-inv";
        default:
            return "show-mask";
    }
}

// IoU 计算
float YoloSegLynxiProcessor::CalculateIou(const cv::Rect2f& a,
                                          const cv::Rect2f& b) const {
    float x1 = std::max(a.x, b.x);
    float y1 = std::max(a.y, b.y);
    float x2 = std::min(a.x + a.width, b.x + b.width);
    float y2 = std::min(a.y + a.height, b.y + b.height);
    if (x2 <= x1 || y2 <= y1) return 0.0F;
    float inter = (x2 - x1) * (y2 - y1);
    float uni   = a.area() + b.area() - inter;
    return uni > 0 ? inter / uni : 0.0F;
}

// 读取 COCO 类别名
std::vector<std::string> YoloSegLynxiProcessor::GetCocoClassNames() {
    return {"person",        "bicycle",      "car",          "motorcycle",
            "airplane",      "bus",          "train",        "truck",
            "boat",          "traffic light","fire hydrant", "stop sign",
            "parking meter", "bench",        "bird",         "cat",
            "dog",           "horse",        "sheep",        "cow",
            "elephant",      "bear",         "zebra",        "giraffe",
            "backpack",      "umbrella",     "handbag",      "tie",
            "suitcase",      "frisbee",      "skis",         "snowboard",
            "sports ball",   "kite",         "baseball bat", "baseball glove",
            "skateboard",    "surfboard",    "tennis racket","bottle",
            "wine glass",    "cup",          "fork",         "knife",
            "spoon",         "bowl",         "banana",       "apple",
            "sandwich",      "orange",       "broccoli",     "carrot",
            "hot dog",       "pizza",        "donut",        "cake",
            "chair",         "couch",        "potted plant", "bed",
            "dining table",  "toilet",       "tv",           "laptop",
            "mouse",         "remote",       "keyboard",     "cell phone",
            "microwave",     "oven",         "toaster",      "sink",
            "refrigerator",  "book",         "clock",        "vase",
            "scissors",      "teddy bear",   "hair drier",   "toothbrush"};
}

}  // namespace msf

