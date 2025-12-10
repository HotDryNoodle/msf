/* MSF YOLOv8-Seg Processor Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "yoloseg_mps_processor.hpp"

#include <gst/gst.h>
#include <gst/video/video.h>

#include <algorithm>

// 注册 GStreamer 元素
DEFINE_GST_ALGORITHM_ELEMENT_WITH_PROPERTIES(
    msf::YoloSegProcessor,
    "YoloSegMps",
    YoloSegMps,
    yoloseg_mps,
    YOLOSEG_MPS,
    "YOLOv8 Segmentation (MPS)",
    "Filter/Video/Segmentor",
    "YOLOv8 segmentation with Apple MPS acceleration",
    "MSF Project");

namespace msf {

#define MODEL_PATH_KEY "model-path"
#define INPUT_SIZE_KEY "input-size"
#define CONF_THRESHOLD_KEY "confidence-threshold"
#define NMS_THRESHOLD_KEY "nms-threshold"
#define USE_MPS_KEY "use-mps"
#define EFFECT_KEY "effect"

namespace {

// 颜色表（固定，避免每帧随机）
const std::vector<cv::Scalar> kPalette = {
    {255, 0, 0},   {0, 255, 0},   {0, 0, 255},   {255, 255, 0},
    {255, 0, 255}, {0, 255, 255}, {128, 0, 0},   {0, 128, 0},
    {0, 0, 128},   {128, 128, 0}, {128, 0, 128}, {0, 128, 128},
    {255, 128, 0}, {128, 255, 0}, {0, 128, 255}, {255, 0, 128}};

std::vector<std::string> GetCocoClassNames() {
    return {"person",        "bicycle",      "car",
            "motorcycle",    "airplane",     "bus",
            "train",         "truck",        "boat",
            "traffic light", "fire hydrant", "stop sign",
            "parking meter", "bench",        "bird",
            "cat",           "dog",          "horse",
            "sheep",         "cow",          "elephant",
            "bear",          "zebra",        "giraffe",
            "backpack",      "umbrella",     "handbag",
            "tie",           "suitcase",     "frisbee",
            "skis",          "snowboard",    "sports ball",
            "kite",          "baseball bat", "baseball glove",
            "skateboard",    "surfboard",    "tennis racket",
            "bottle",        "wine glass",   "cup",
            "fork",          "knife",        "spoon",
            "bowl",          "banana",       "apple",
            "sandwich",      "orange",       "broccoli",
            "carrot",        "hot dog",      "pizza",
            "donut",         "cake",         "chair",
            "couch",         "potted plant", "bed",
            "dining table",  "toilet",       "tv",
            "laptop",        "mouse",        "remote",
            "keyboard",      "cell phone",   "microwave",
            "oven",          "toaster",      "sink",
            "refrigerator",  "book",         "clock",
            "vase",          "scissors",     "teddy bear",
            "hair drier",    "toothbrush"};
}

SegEffectMode ParseEffect(const std::string& effect_str) {
    if (effect_str == "add-mask") return SegEffectMode::AddMask;
    if (effect_str == "add-mask-inv") return SegEffectMode::AddMaskInv;
    return SegEffectMode::ShowMask;
}

std::string EffectToString(SegEffectMode mode) {
    switch (mode) {
        case SegEffectMode::AddMask:
            return "add-mask";
        case SegEffectMode::AddMaskInv:
            return "add-mask-inv";
        default:
            return "show-mask";
    }
}

float CalculateIou(const cv::Rect2f& a, const cv::Rect2f& b) {
    float x1 = std::max(a.x, b.x);
    float y1 = std::max(a.y, b.y);
    float x2 = std::min(a.x + a.width, b.x + b.width);
    float y2 = std::min(a.y + a.height, b.y + b.height);
    if (x2 <= x1 || y2 <= y1) return 0.0F;
    float inter = (x2 - x1) * (y2 - y1);
    float uni   = a.area() + b.area() - inter;
    return uni > 0 ? inter / uni : 0.0F;
}

}  // namespace

// 构造函数
YoloSegProcessor::YoloSegProcessor()
    : model_path_("data/yolov8n-seg_mps.torchscript"),
      input_size_(640),
      conf_threshold_(0.25F),
      nms_threshold_(0.45F),
      use_mps_(true),
      effect_mode_(SegEffectMode::ShowMask),
      model_initialized_(false),
      allow_in_place_(true),
      device_(at::kMPS) {
    class_names_ = GetCocoClassNames();
}

// 处理单帧（非就地）
GstFlowReturn YoloSegProcessor::ProcessFrame(GstVideoFrame& in_frame,
                                             GstVideoFrame& out_frame) {
    if (!model_initialized_ && !InitializeModel()) { return GST_FLOW_ERROR; }

    try {
        cv::Mat          input_image = ConvertGstFrameToMat(in_frame);
        PreprocessResult prep        = PreprocessImage(input_image);

        std::vector<torch::jit::IValue> inputs;
        inputs.emplace_back(prep.tensor);

        at::IValue output_value;
        {
            at::NoGradGuard no_grad;
            output_value = module_.forward(inputs);
        }

        auto detections = PostprocessOutput(output_value, prep);

        if (effect_mode_ == SegEffectMode::ShowMask) {
            cv::Mat vis = ComposeShowMask(input_image, detections);
            ConvertMatToGstFrame(vis, out_frame);
        }
        else {
            cv::Mat combined =
                BuildCombinedMask(input_image.size(), detections);
            if (effect_mode_ == SegEffectMode::AddMaskInv) {
                cv::bitwise_not(combined, combined);
            }
            cv::Mat result;
            cv::bitwise_and(input_image, input_image, result, combined);
            ConvertMatToGstFrame(result, out_frame);
        }
    } catch (const std::exception& e) {
        if (device_.type() == at::kMPS &&
            std::string(e.what()).find("mps") != std::string::npos) {
            GST_WARNING("MPS device error, falling back to CPU: %s", e.what());
            device_ = at::Device(at::kCPU);
            module_.to(device_);
            model_initialized_ = true;
            return ProcessFrame(in_frame, out_frame);
        }
        GST_ERROR("YoloSeg processing failed: %s", e.what());
        return GST_FLOW_ERROR;
    }

    return GST_FLOW_OK;
}

// 就地处理单帧
GstFlowReturn YoloSegProcessor::ProcessFrameIp(GstVideoFrame& frame) {
    if (!allow_in_place_) { return GST_FLOW_NOT_SUPPORTED; }

    if (!model_initialized_ && !InitializeModel()) { return GST_FLOW_ERROR; }

    try {
        cv::Mat          input_image = ConvertGstFrameToMat(frame);
        PreprocessResult prep        = PreprocessImage(input_image);

        std::vector<torch::jit::IValue> inputs;
        inputs.emplace_back(prep.tensor);

        at::IValue output_value;
        {
            at::NoGradGuard no_grad;
            output_value = module_.forward(inputs);
        }

        auto detections = PostprocessOutput(output_value, prep);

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
        if (device_.type() == at::kMPS &&
            std::string(e.what()).find("mps") != std::string::npos) {
            GST_WARNING("MPS device error, falling back to CPU: %s", e.what());
            device_ = at::Device(at::kCPU);
            module_.to(device_);
            model_initialized_ = true;
            return ProcessFrameIp(frame);
        }
        GST_ERROR("YoloSeg in-place processing failed: %s", e.what());
        return GST_FLOW_ERROR;
    }

    return GST_FLOW_OK;
}

// 配置输入输出信息
bool YoloSegProcessor::SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) {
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

    GST_WARNING("Unsupported input format for YoloSeg: %s",
                gst_video_format_to_string(in_format));
    return false;
}

// 属性定义
PropertyDefinitions YoloSegProcessor::GetPropertyDefinitions() const {
    PropertyDefinitions defs;

    PropertyDefinition model_path_def(
        MODEL_PATH_KEY, PROPERTY_TYPE_STRING,
        PropertyValue("data/yolov8n-seg_mps.torchscript"),
        "Path to YOLOv8-seg TorchScript model file");
    defs.emplace_back(model_path_def);

    PropertyDefinition input_size_def(INPUT_SIZE_KEY, PROPERTY_TYPE_INTEGER,
                                      PropertyValue(640),
                                      "Model input size (square)");
    input_size_def.min_value = Optional<PropertyValue>(PropertyValue(320));
    input_size_def.max_value = Optional<PropertyValue>(PropertyValue(1280));
    defs.emplace_back(input_size_def);

    PropertyDefinition conf_def(CONF_THRESHOLD_KEY, PROPERTY_TYPE_FLOAT,
                                PropertyValue(0.25F),
                                "Detection confidence threshold");
    conf_def.min_value = Optional<PropertyValue>(PropertyValue(0.0F));
    conf_def.max_value = Optional<PropertyValue>(PropertyValue(1.0F));
    defs.emplace_back(conf_def);

    PropertyDefinition nms_def(NMS_THRESHOLD_KEY, PROPERTY_TYPE_FLOAT,
                               PropertyValue(0.45F), "NMS IoU threshold");
    nms_def.min_value = Optional<PropertyValue>(PropertyValue(0.0F));
    nms_def.max_value = Optional<PropertyValue>(PropertyValue(1.0F));
    defs.emplace_back(nms_def);

    defs.emplace_back(USE_MPS_KEY, PROPERTY_TYPE_BOOLEAN, PropertyValue(true),
                      "Use Metal Performance Shaders");

    PropertyDefinition effect_def(
        EFFECT_KEY, PROPERTY_TYPE_STRING, PropertyValue("show-mask"),
        "Mask effect: show-mask | add-mask | add-mask-inv");
    defs.emplace_back(effect_def);

    return defs;
}

// 设置属性
bool YoloSegProcessor::SetProperty(const std::string&   name,
                                   const PropertyValue& value) {
    if (name == MODEL_PATH_KEY) {
        model_path_        = value.Get<std::string>();
        model_initialized_ = false;
    }
    else if (name == INPUT_SIZE_KEY) {
        input_size_        = value.Get<int>();
        model_initialized_ = false;
    }
    else if (name == CONF_THRESHOLD_KEY) {
        conf_threshold_ = value.Get<float>();
    }
    else if (name == NMS_THRESHOLD_KEY) { nms_threshold_ = value.Get<float>(); }
    else if (name == USE_MPS_KEY) {
        use_mps_           = value.Get<bool>();
        model_initialized_ = false;
    }
    else if (name == EFFECT_KEY) {
        effect_mode_ = ParseEffect(value.Get<std::string>());
    }
    else {
        GST_WARNING("Unknown property: %s", name.c_str());
        return false;
    }
    return true;
}

// 获取属性
PropertyValue YoloSegProcessor::GetProperty(const std::string& name) const {
    if (name == MODEL_PATH_KEY) return PropertyValue(model_path_);
    if (name == INPUT_SIZE_KEY) return PropertyValue(input_size_);
    if (name == CONF_THRESHOLD_KEY) return PropertyValue(conf_threshold_);
    if (name == NMS_THRESHOLD_KEY) return PropertyValue(nms_threshold_);
    if (name == USE_MPS_KEY) return PropertyValue(use_mps_);
    if (name == EFFECT_KEY) return PropertyValue(EffectToString(effect_mode_));
    return PropertyValue(std::string(""));
}

// 初始化模型
bool YoloSegProcessor::InitializeModel() {
    try {
        module_ = torch::jit::load(model_path_);
        module_.eval();

        if (use_mps_) {
            try {
                at::Device mps_device(at::kMPS);
                at::Tensor test_tensor = at::rand({2, 2}, mps_device);
                (void)test_tensor;
                device_ = mps_device;
                GST_INFO("Using MPS device for YoloSeg");
            } catch (const std::exception& e) {
                device_ = at::Device(at::kCPU);
                GST_WARNING("MPS not available, using CPU: %s", e.what());
            }
        }
        else {
            device_ = at::Device(at::kCPU);
            GST_INFO("Using CPU device for YoloSeg");
        }

        module_.to(device_);
        model_initialized_ = true;
        return true;
    } catch (const std::exception& e) {
        GST_ERROR("Failed to initialize YoloSeg model: %s", e.what());
        return false;
    }
}

// 将Gst帧转换为Mat
cv::Mat YoloSegProcessor::ConvertGstFrameToMat(GstVideoFrame& frame) {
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
            GST_ERROR("Unsupported format for YoloSeg: %s",
                      gst_video_format_to_string(format));
            result = cv::Mat::zeros(height, width, CV_8UC3);
            break;
    }
    return result;
}

// 将Mat写回Gst帧
void YoloSegProcessor::ConvertMatToGstFrame(const cv::Mat& mat,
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
YoloSegProcessor::PreprocessResult YoloSegProcessor::PreprocessImage(
    const cv::Mat& image) {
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

    cv::Mat padded(input_size_, input_size_, CV_8UC3,
                   cv::Scalar(114, 114, 114));
    resized.copyTo(padded(cv::Rect(prep.pad_x, prep.pad_y, prep.new_size.width,
                                   prep.new_size.height)));

    cv::Mat rgb;
    cv::cvtColor(padded, rgb, cv::COLOR_BGR2RGB);
    rgb.convertTo(rgb, CV_32F, 1.0 / 255.0);

    at::Tensor tensor = at::from_blob(rgb.data, {input_size_, input_size_, 3},
                                      at::TensorOptions().dtype(at::kFloat))
                            .clone();
    tensor      = tensor.permute({2, 0, 1});
    tensor      = tensor.unsqueeze(0);
    tensor      = tensor.to(device_);
    prep.tensor = tensor;
    return prep;
}

// 输出后处理
std::vector<SegmentationResult> YoloSegProcessor::PostprocessOutput(
    const at::IValue& output_value, const PreprocessResult& prep) {
    at::Tensor det_tensor;
    at::Tensor proto_masks;

    if (output_value.isTensor()) { det_tensor = output_value.toTensor(); }
    else if (output_value.isTuple()) {
        auto elems = output_value.toTuple()->elements();
        if (!elems.empty()) { det_tensor = elems[0].toTensor(); }
        if (elems.size() > 1 && elems[1].isTensor()) {
            proto_masks = elems[1].toTensor();
        }
    }
    else {
        GST_ERROR("Unsupported YoloSeg output type");
        return {};
    }

    det_tensor = det_tensor.to(at::kCPU);
    if (proto_masks.defined()) { proto_masks = proto_masks.to(at::kCPU); }

    if (det_tensor.dim() == 3 && det_tensor.size(0) == 1) {
        det_tensor = det_tensor.squeeze(0);
    }
    if (det_tensor.dim() != 2) {
        GST_ERROR("Unexpected detection tensor shape");
        return {};
    }
    if (det_tensor.size(0) != 116) { det_tensor = det_tensor.transpose(0, 1); }

    det_tensor = det_tensor.contiguous();

    auto accessor  = det_tensor.accessor<float, 2>();  // [props, num]
    int  props_dim = det_tensor.size(0);
    int  num_props = det_tensor.size(1);

    int num_classes = props_dim - 4 - 32;
    if (num_classes <= 0) {
        GST_ERROR("Invalid class count derived from props_dim=%d", props_dim);
        return {};
    }

    struct Candidate {
        cv::Rect2f bbox;
        float      confidence;
        int        class_id;
        int        index;
    };

    std::vector<Candidate> candidates;
    candidates.reserve(num_props);

    // step1: 置信度筛选
    for (int i = 0; i < num_props; ++i) {
        float cx = accessor[0][i];
        float cy = accessor[1][i];
        float w  = accessor[2][i];
        float h  = accessor[3][i];

        float max_conf = 0.0F;
        int   class_id = -1;
        for (int c = 0; c < num_classes; ++c) {
            float conf = accessor[4 + c][i];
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
    std::vector<int>  keep_indices;
    keep_indices.reserve(candidates.size());

    for (size_t i = 0; i < candidates.size(); ++i) {
        if (suppressed[i]) continue;
        keep_indices.push_back(static_cast<int>(i));
        for (size_t j = i + 1; j < candidates.size(); ++j) {
            if (suppressed[j]) continue;
            if (candidates[i].class_id != candidates[j].class_id) continue;
            float iou = CalculateIou(candidates[i].bbox, candidates[j].bbox);
            if (iou > nms_threshold_) suppressed[j] = true;
        }
    }

    // step3: 生成 mask
    std::vector<SegmentationResult> results;
    results.reserve(keep_indices.size());
    for (int idx : keep_indices) {
        const auto& cand      = candidates[static_cast<size_t>(idx)];
        int         base      = cand.index;
        int         mask_base = 4 + num_classes;

        std::vector<float> mask_coeffs(32, 0.0F);
        for (int m = 0; m < 32; ++m) {
            mask_coeffs[m] = accessor[mask_base + m][base];
        }

        SegmentationResult det{cand.bbox, cand.confidence, cand.class_id,
                               cv::Mat()};
        det.mask = GenerateMask(proto_masks, mask_coeffs, det, prep);
        results.emplace_back(std::move(det));
    }

    return results;
}

// 生成单实例掩码
cv::Mat YoloSegProcessor::GenerateMask(const at::Tensor&         proto_masks,
                                       const std::vector<float>& mask_coeffs,
                                       const SegmentationResult& det,
                                       const PreprocessResult&   prep) {
    if (!proto_masks.defined()) {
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

    at::Tensor proto = proto_masks;
    if (proto.dim() == 4 && proto.size(0) == 1) { proto = proto.squeeze(0); }
    if (proto.dim() != 3) {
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

    at::Tensor coeff =
        torch::tensor(mask_coeffs, torch::TensorOptions().dtype(at::kFloat));
    if (coeff.device() != proto.device()) { coeff = coeff.to(proto.device()); }

    at::Tensor mask =
        torch::sigmoid(torch::sum(coeff.view({32, 1, 1}) * proto, 0));
    at::Tensor mask_cpu = mask.to(at::kCPU).contiguous();

    cv::Mat mask_mat(mask_cpu.size(0), mask_cpu.size(1), CV_32F,
                     mask_cpu.data_ptr<float>());
    mask_mat = mask_mat.clone();

    cv::Mat mask_resized;
    cv::resize(mask_mat, mask_resized, cv::Size(input_size_, input_size_), 0, 0,
               cv::INTER_LINEAR);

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
cv::Mat YoloSegProcessor::ComposeShowMask(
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
cv::Mat YoloSegProcessor::BuildCombinedMask(
    const cv::Size& size, const std::vector<SegmentationResult>& detections) {
    cv::Mat combined = cv::Mat::zeros(size, CV_8UC1);
    for (const auto& det : detections) {
        if (det.mask.empty()) continue;
        cv::bitwise_or(combined, det.mask, combined);
    }
    return combined;
}

}  // namespace msf
