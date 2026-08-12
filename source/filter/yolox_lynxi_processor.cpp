/* MSF YOLOvx With lynxi Processor Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "yolox_lynxi_processor.hpp"

#include <gst/gst.h>
#include <gst/video/video-format.h>

#include <atomic>
#include <future>

#include "environment.h"
#include "func.h"
#include "yolovXPostProcess.h"
#include "unit.hpp"
#include "msf_logger.hpp"
#include "meta/meta_detect.hpp"
#include "meta/meta_infer_timing.hpp"
#include "meta/meta_factory.hpp"

// #define TRACE (0)
#ifndef TRACE
#define MY_PRINTF(...)
#else
#define MY_PRINTF(...) GST_INFO(__VA_ARGS__)
#endif

// 后处理线程个数
const int32_t MAX_POST_PROCESS_THREAD_NUM = 1;
const int32_t MODEL_NUM                   = 1;
// std::atomic_uint32_t per_times;
// std::atomic_uint32_t infer_times;
// std::atomic_uint32_t post_times;

// 使用增强版宏生成专属 GStreamer 元素类型和属性支持
DEFINE_GST_ALGORITHM_ELEMENT_WITH_PROPERTIES(
    msf::YolovXProcessor,
    "YoloxDetection",                                   // 算法类型名
    YolovXDetection,                                    // GStreamer元素类名
    yolovX_detection,                                   // 小写元素名
    YOLOVX_DETECTION,                                   // 大写元素名
    "YOLOvX Object Detection",                          // 显示名称
    "Filter/Video/Detector",                            // 分类
    "YOLOv8 object detection with Lynxi acceleration",  // 描述
    "MSF Project");                                     // 作者

using LynData = lynsdk::LynData;
using CPUData = lynsdk::CPUData;
using Stream  = lynsdk::Stream;
using Model   = lynsdk::Model;

extern Yolov5sConfig default_yolov5s_config;

namespace lyn_param {
static const std::unordered_map<std::string, EChannelType> kImgChannelType = {
    {"gray", EChannelType::gray},
    {"rgb", EChannelType::rgb},
    {"bgr", EChannelType::bgr}};

EChannelType get_channeltype(const std::string& key) {
    auto it = kImgChannelType.find(key);
    if (it != kImgChannelType.end()) { return it->second; }
    else { return EChannelType::undefined; }
}

static YoloParam kYoloParam;

}  // namespace lyn_param

cv::Mat make_model_input(cv::Mat& input) {
    cv::Mat output;
    if (1 == input.channels()) {
        switch (lyn_param::kYoloParam.type) {
            case lyn_param::EChannelType::gray:
                output = input.clone();

                break;
            case lyn_param::EChannelType::rgb:
                cv::cvtColor(input, output, cv::COLOR_GRAY2RGB);
                break;
            case lyn_param::EChannelType::bgr:
                cv::cvtColor(input, output, cv::COLOR_GRAY2BGR);
                break;

            default:
                output = input.clone();
                break;
        }
    }
    else {  // 输入三通道
        switch (lyn_param::kYoloParam.type) {
            case lyn_param::EChannelType::gray:
                cv::cvtColor(input, output, cv::COLOR_RGB2GRAY);
                break;
            case lyn_param::EChannelType::rgb:
                output = input.clone();
                break;
            case lyn_param::EChannelType::bgr:
                cv::cvtColor(input, output, cv::COLOR_RGB2BGR);
                break;
            default:
                output = input.clone();
                break;
        }
    }
    return output;
}

namespace msf {

#define MODEL_PATH_KEY "model-path"
#define CONFIG_THRESHOLD_KEY "confidence-threshold"
#define NMS_THRESHOLD_KEY "nms-threshold"
#define YOLO_TYPE_KEY "yolo-type"
#define DEVICE_ID_KEY "device-id"
#define DRAW_DETECTIONS_KEY "draw-detections"

static void AttachInferTimingToBuffer(GstBuffer* buffer, double infer_ms,
                                      uint64_t tile_count) {
    MetaInferTimingImpl timing;
    timing.infer_ms = infer_ms;
    timing.tile_count = tile_count;
    if (!MetaFactory::AddMetaToBuffer(buffer, timing)) {
        GST_WARNING("Failed to add infer timing meta to buffer");
    }
}

bool Cutter::get_next(ImageInfo& res) {
    size_t max_x = ceil(float(width_ - crop_) / float(stride_)) + 1;
    size_t max_y = ceil(float(height_ - crop_) / float(stride_)) + 1;
    std::lock_guard<std::mutex> lock(mutex_);
    ++index_;
    if (index_ > (max_x * max_y)) { return false; }
    res.x_offset = ((index_ - 1) % max_x) * stride_;
    res.y_offset = ((index_ - 1) / max_x) * stride_;

    res.x_offset =
        (res.x_offset + crop_ > width_) ? (width_ - crop_) : res.x_offset;
    res.y_offset =
        (res.y_offset + crop_ > height_) ? (height_ - crop_) : res.y_offset;

    return true;
}

/**
 * @brief 预处理(ipe_ops::Crop)线程
 * @param[chipID]: 用于进行预处理的芯片ID
 * @param[Model]:  根据模型输出tensor的size，确定预处输出的数据qImage
 * @param[src_width]: 需要切片图像的width
 * @param[src_height]: 需要切片图像的height
 * @param[src] [LynData]: 需要切片的原始数据
 * @param[Cutter]：用于图像切片的类
 * @return[qImage]  :用于APU Infer的图像队列
 *
 */
void preProcessThread(uint32_t                             chipId,
                      const Model&                         model,
                      const cv::Mat&                       origin,
                      Cutter&                              cutter,
                      Queue<std::shared_ptr<Image4Infer>>& qImage) try {
    Environment::GetInstance()->setContext(chipId);
    // 模型输入的尺寸和bath size
    auto   tensorInput = model.get_model_desc().input.at(0);
    size_t modelWidth  = tensorInput.dims.at(2);
    size_t modelHeight = tensorInput.dims.at(1);

    // int batchSize = model.get_batch_size();
    // 进行ipe图像转换，将转换后的数据放进模型输入图片数据缓存中

    ImageInfo    info{0, 0, 0};
    CPUTimePoint perStart;
    // static int pre_num;
    // pre_num = 0;
    while (cutter.get_next(info)) {
        // 图像切片
        auto roi = origin(
            cv::Rect(info.x_offset, info.y_offset, modelWidth, modelHeight));
        // 输入灰度图
        auto model_input = make_model_input(roi);
        qImage.wait();
        std::shared_ptr<DataPool<LynData>> inPool(
            new DataPool<LynData>(2, model.get_inputs_size(), 1));
        //	imgInfo;
        std::shared_ptr<Image4Infer> img(
            new Image4Infer{inPool->get(), ImageInfo()},
            [inPool](Image4Infer* img) {
                inPool->put(img->imgData);
                delete img;
            });
        img->imgInfo = info;
        // [out_put]:: img->imgData.slice(0, 1)
        auto input_channel = 
            (lyn_param::kYoloParam.type == lyn_param::EChannelType::gray ? 1
                                                                         : 3);
        lynMemcpy(img->imgData.pointer(), model_input.ptr(),
                  modelWidth * modelHeight * input_channel, ClientToServer);
        // img->imgData.slice(0, 1)
        qImage.put(img);
        // per_times++;
        // std::this_thread::sleep_for(1ms);
    }  // end while

    // CPUTimePoint perEnd;
    // MY_PRINTF("[LYN preProcessThread] per_thread::time %f\ttimes:%d\n",
    // getTimeInterval(perStart, perEnd), per_times.load());
} catch (Error& e) {
    MY_PRINTF("chip %d occur error [preProcessThread].\n", chipId);
    throw e;
}

// 推理线程
/**
 * @brief 推理线程
 * @param[chipID]: 用于进行预处理的芯片ID
 * @param[Model]:
 * @param[qImage]  :用于APU Infer的图像队列
 * @param[src_height]: 需要切片图像的height
 * @param[src] [LynData]: 需要切片的原始数据
 * @param[Cutter]：用于图像切片的类
 * @return[qImage]  :用于APU Infer的图像队列
 *
 */
void inferThread(uint32_t                        chipId,
                 const Model&                    model,
                 Stream*                         sendStream,
                 Stream*                         recvStream,
                 Queue<shared_ptr<Image4Infer>>& qImage,
                 Queue<shared_ptr<InferRes>>&    qInferResult,
                 bool&                           preProcExit,
                 std::mutex&                     mtxPreProcExit,
                 std::atomic<double>&            frame_infer_ms,
                 std::atomic<uint64_t>&          frame_tile_count) try {
    // CPUTimePoint inferStart;
    Environment::GetInstance()->setContext(chipId);

    auto modelDesc = model.get_model_desc();

    int batchSize = model.get_batch_size();

    // 模型推理输出数据缓存池
    DataPool<LynData> outPool(2, model.get_outputs_size(), batchSize);
    // 模型推理输出数据缓存池
    shared_ptr<DataPool<CPUData>> inferDataPool(
        new DataPool<CPUData>(20, model.get_outputs_size(), batchSize));

    while (1) {
// CPUTimePoint predit_begin;
        // 当模型输入图片队列没有可处理的数据，并且预处理线程已全部退出时，退出推理线程
        {
            std::lock_guard<std::mutex> l(mtxPreProcExit);
            if ((!qImage.size()) && preProcExit) { break; }
        }
        // MY_PRINTF("do infer!!!qImage.size::%d \n", qImage.size());
        shared_ptr<Image4Infer> img;
        // 从模型输入图片队列中取一帧，当队列为空时会阻塞线程，需要捕获QueueClosed异常以便正常退出线程
        try {
            img = qImage.get();
        } catch (QueueClosed& e) {
            MY_PRINTF("chip %d occur error in [inferThread0].\n", chipId);
            break;
        }

        // 从模型推理输出数据缓存池取出一块缓存，保存推理结果
        LynData modelOut = outPool.get();

        CPUTimePoint predit_begin;
        model.predict(*sendStream, *recvStream, img->imgData, modelOut);

        // 线程退出，清理
        sendStream->wait();
        recvStream->wait();
        CPUTimePoint t2;
        frame_infer_ms.fetch_add(getTimeInterval(predit_begin, t2));
        frame_tile_count.fetch_add(1);
        shared_ptr<InferRes> inferResult(
            new InferRes{inferDataPool->get(), img->imgInfo},
            [inferDataPool](InferRes* p) {
                inferDataPool->put(p->inferData);
                delete p;
            });
        modelOut.read(inferResult->inferData);
        qInferResult.put(inferResult);
        outPool.put(modelOut);
    }

} catch (Error& e) {
    MY_PRINTF("chip %d occur error [inferThread1].\n", chipId);
    throw e;
}

/**
 * @brief 对【单张】 图像(640*640)进行 后处理:tensor -> vector<[bbox, score,
 * label...] >
 * @param[deviceId] 指定的芯片
 * @param[streamNum] 并行流处理个数
 * @param[modelPath] 模型路径
 */
std::vector<Detection> doYolovXPostProcess(InferRes* inferResult,
                                           const int modelW,
                                           const int modelH) {
    // 解析数据
    YoloPostProcessInfo_t post_info;
    memset(&post_info, 0, sizeof(YoloPostProcessInfo_t));
    post_info.class_num = 2;
    post_info.is_pad_resize = 1;
    /*官网给出的测试精度用的参数是0.001，测试发现精度比0.005高不到0.4%，但后处理时间变长了不少，最终性能要低一些，需要取舍*/
    post_info.score_threshold = lyn_param::kYoloParam.score_threshold; /*0.001*/
    post_info.nms_threshold   = lyn_param::kYoloParam.nms_threshold;
    post_info.nms_top_k       = lyn_param::kYoloParam.nms_top_k;
    post_info.width           = modelW;
    post_info.height          = modelH;
    post_info.ori_width       = modelW;
    post_info.ori_height      = modelH;
    post_info.output_tensor =
        (int16_t*)inferResult->inferData.slice(0, 1).pointer();
    if (lyn_param::kYoloParam.yolo_type == lyn_param::EYoloType::yolov5) {
        GST_DEBUG("Using YOLOv5 post-processing");
        return Yolov5sPostProcess(&post_info);
    }
    else if(lyn_param::kYoloParam.yolo_type == lyn_param::EYoloType::yolov8){
        GST_DEBUG("Using YOLOv8 post-processing");
        return Yolov8sPostProcess(&post_info);
    }
    else if (lyn_param::kYoloParam.yolo_type == lyn_param::EYoloType::yolov9) {
        GST_DEBUG("Using YOLOv9 post-processing");
        return Yolov9sPostProcess(&post_info);
    }
    else { 
        GST_WARNING("Unknown yolo_type: %d, falling back to YOLOv5", 
            static_cast<int>(lyn_param::kYoloParam.yolo_type));
        return Yolov5sPostProcess(&post_info); 
    }
}

// 后处理线程
void postProcessThread(uint32_t                     chipId,
                       const Model&                 model,
                       Queue<shared_ptr<InferRes>>& qInferResult,
                       std::vector<Detection>&      res_detect,
                       bool&                        inferExit,
                       std::mutex&                  mtxInferExit) try {
    // CPUTimePoint postStart;
    while (1) {
        {
            std::lock_guard<std::mutex> l(mtxInferExit);
            if ((!qInferResult.size()) && inferExit) {
                // 当推理结果队列没有可处理的数据，并且推理线程已退出时，退出后处理线程
                break;
            }
        }

        // 从队列中取出结果，进行解析
        shared_ptr<InferRes> inferResult;

        // 从模型输入图片队列中取一帧，当队列为空时会阻塞线程，需要捕获QueueClosed异常以便正常退出线程
        try {
            inferResult = qInferResult.get();
        } catch (QueueClosed& e) {
            // std::cerr <<"Chip:"<< chipId << " Caught exception: " << e.what() << std::endl;
            break;
        }

        // CPUTimePoint postPorcessStart;
        auto modelDesc = model.get_model_desc();
        auto res =
            doYolovXPostProcess(inferResult.get(), modelDesc.input[0].dims[2],
                                modelDesc.input[0].dims[1]);
        for (auto& m : res) {
            m.bbox.xmax += inferResult->imgInfo.x_offset;
            m.bbox.xmin += inferResult->imgInfo.x_offset;
            m.bbox.ymin += inferResult->imgInfo.y_offset;
            m.bbox.ymax += inferResult->imgInfo.y_offset;
        }
        res_detect.insert(res_detect.end(), res.begin(), res.end());
        // post_times++;
        // MY_PRINTF("[LYN postProcessThread] post times::%d\r\n",
        // post_times.load()); using namespace std::literals;
        // std::this_thread::sleep_for(1ms);
    }
    CPUTimePoint postEnd;
} catch (Error& e) {
    MY_PRINTF("chip %d occur error [postProcessThread].\n", chipId);
    throw e;
}

void ProcessResults(std::vector<Detection>& results) {
    std::vector<Detection> res_temp;
    yolo5Nms(results, lyn_param::kYoloParam.nms_threshold,
             lyn_param::kYoloParam.nms_top_k, res_temp, false);
    results.swap(res_temp);
}

YolovXProcessor::YolovXProcessor()
    : deviceId_(0)
    , streamNum_(1)
    , model_path_("../../data/Net_V9T")
    , draw_detections_(true) {}

GstFlowReturn YolovXProcessor::ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) {
    try {
        // Run prediction on input frame
        Predict(in_frame);

        // Convert input frame to cv::Mat
        cv::Mat input_image = util::ConvertGstFrameToMat(in_frame);
        
        cv::Mat processed_image(input_image.size(), CV_8UC3, GST_VIDEO_FRAME_PLANE_DATA(&out_frame, 0),
                       GST_VIDEO_FRAME_PLANE_STRIDE(&out_frame, 0));
        input_image.copyTo(processed_image);

        // Attach detection meta for downstream
        if (!res_detect_.empty()) {
            MetaDetectImpl detect_meta;
            detect_meta.detect_count = res_detect_.size();
            detect_meta.detects.reserve(res_detect_.size());
            for (const auto& m : res_detect_) {
                float w = m.bbox.xmax - m.bbox.xmin;
                float h = m.bbox.ymax - m.bbox.ymin;
                detect_meta.detects.emplace_back(m.bbox.xmin, m.bbox.ymin, w, h,
                                                 m.score, m.id);
            }
            if (!MetaFactory::AddMetaToBuffer(out_frame.buffer, detect_meta)) {
                GST_WARNING("Failed to add detection meta to buffer");
            }
        }
        AttachInferTimingToBuffer(out_frame.buffer, frame_infer_ms_.load(),
                                  frame_tile_count_.load());

        // Draw detection results
        if (draw_detections_) {
            for (auto&& m : res_detect_) {
                cv::Point tl(m.bbox.xmin, m.bbox.ymin);
                cv::Point br(m.bbox.xmax, m.bbox.ymax);
                // 画矩形
                cv::rectangle(processed_image, tl, br, cv::Scalar(0, 255, 0), 2);
                // 写注释
                std::string text =
                    std::to_string(m.id) + ":" + std::to_string(m.score);
                cv::putText(processed_image, text, cv::Point(tl.x, tl.y - 10),
                            cv::FONT_HERSHEY_SIMPLEX, 0.9, cv::Scalar(0, 255, 0),
                            2);
            }
        }
    } catch (const std::exception& e) {
        GST_ERROR("YOLOvX Lyxin processing failed: %s", e.what());
        return GST_FLOW_ERROR;
    }
    return GST_FLOW_OK;
}

GstFlowReturn YolovXProcessor::ProcessFrameIp(GstVideoFrame& frame){
    try {
        // Run prediction on input frame
        Predict(frame);
        cv::Mat input_image = util::ConvertGstFrameToMat(frame);
        // Attach detection meta for downstream
        if (!res_detect_.empty()) {
            MetaDetectImpl detect_meta;
            detect_meta.detect_count = res_detect_.size();
            detect_meta.detects.reserve(res_detect_.size());
            for (const auto& m : res_detect_) {
                float w = m.bbox.xmax - m.bbox.xmin;
                float h = m.bbox.ymax - m.bbox.ymin;
                detect_meta.detects.emplace_back(m.bbox.xmin, m.bbox.ymin, w, h,
                                                 m.score, m.id);
            }
            if (!MetaFactory::AddMetaToBuffer(frame.buffer, detect_meta)) {
                GST_WARNING("Failed to add detection meta to buffer (ip)");
            }
        }
        AttachInferTimingToBuffer(frame.buffer, frame_infer_ms_.load(),
                                  frame_tile_count_.load());

       // Draw detection results
        if (draw_detections_) {
            for (auto&& m : res_detect_) {
                cv::Point tl(m.bbox.xmin, m.bbox.ymin);
                cv::Point br(m.bbox.xmax, m.bbox.ymax);
                // 画矩形
                cv::rectangle(input_image, tl, br, cv::Scalar(0, 255, 0), 2);
                // 写注释
                std::string text =
                    std::to_string(m.id) + ":" + std::to_string(m.score);
                cv::putText(input_image, text, cv::Point(tl.x, tl.y - 10),
                            cv::FONT_HERSHEY_SIMPLEX, 0.9, cv::Scalar(0, 255, 0),
                            2);
            }
        }
    } catch (const std::exception& e) {
        GST_ERROR("YOLOvX Lyxin processing failed: %s", e.what());
        return GST_FLOW_ERROR;
    }
    return GST_FLOW_OK;
}
bool YolovXProcessor::SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) {
    if (GST_VIDEO_INFO_FORMAT(&in_info) == GST_VIDEO_INFO_FORMAT(&out_info)) {
        return true;
    }
    else return false;
}

// Property management methods (New property system)
PropertyDefinitions YolovXProcessor::GetPropertyDefinitions() const {
    PropertyDefinitions definitions;

    PropertyDefinition model_path_def(MODEL_PATH_KEY, PROPERTY_TYPE_STRING,
                                      PropertyValue("data/Net_V9"),
                                      "Path to Lynxi YOLOvX model dir");
    definitions.emplace_back(model_path_def);

    // Confidence threshold property
    PropertyDefinition conf_threshold_def(
        CONFIG_THRESHOLD_KEY, PROPERTY_TYPE_FLOAT, PropertyValue(0.25f),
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

    // yolo type
    PropertyDefinition yolo_type_def(YOLO_TYPE_KEY, PROPERTY_TYPE_INTEGER,
                                     PropertyValue(0),
                                     "Yolo type (0=YOLOV5, 1=YOLOV8, 2=YOLOV9)");
    yolo_type_def.min_value = Optional<PropertyValue>(PropertyValue(0));
    yolo_type_def.max_value = Optional<PropertyValue>(PropertyValue(2));
    definitions.emplace_back(yolo_type_def);

    // device id
    PropertyDefinition device_def(DEVICE_ID_KEY, PROPERTY_TYPE_INTEGER,
                                  PropertyValue(0),
                                  "Lynxi device id (0 or 1)");
    device_def.min_value = Optional<PropertyValue>(PropertyValue(0));
    device_def.max_value = Optional<PropertyValue>(PropertyValue(1));
    definitions.emplace_back(device_def);

    // draw detections
    PropertyDefinition draw_def(DRAW_DETECTIONS_KEY, PROPERTY_TYPE_BOOLEAN,
                                PropertyValue(true),
                                "Draw detection bounding boxes");
    definitions.emplace_back(draw_def);

    return definitions;
}

bool YolovXProcessor::SetProperty(const std::string&   name,
                                  const PropertyValue& value) {
    auto defines = GetPropertyDefinitions();
    auto it      = std::find_if(defines.begin(), defines.end(),
                                [&name](PropertyDefinition& m) {
                               if (m.name == name) return true;
                               return false;
                           });
    if (it != defines.end() && it->ValidateValue(value)) {
        // TODO:
        bool needs_reconfiguration = false;
        if (name == MODEL_PATH_KEY) {
            model_path_           = value.Get<std::string>();
            needs_reconfiguration = true;
        }
        else if (name == CONFIG_THRESHOLD_KEY) {
            lyn_param::kYoloParam.score_threshold = value.Get<float>();
        }
        else if (name == NMS_THRESHOLD_KEY) {
            lyn_param::kYoloParam.nms_threshold = value.Get<float>();
        }
        else if (name == YOLO_TYPE_KEY) {
            int yolo_type_value = value.Get<int>();
            if (yolo_type_value == 0) {
                lyn_param::kYoloParam.yolo_type = lyn_param::EYoloType::yolov5;
            }
            else if (yolo_type_value == 1) {
                lyn_param::kYoloParam.yolo_type = lyn_param::EYoloType::yolov8;
            }
            else if(yolo_type_value == 2){
                lyn_param::kYoloParam.yolo_type = lyn_param::EYoloType::yolov9;
            }
            else {
                GST_WARNING("Invalid yolo-type value: %d, using yolov5",
                            yolo_type_value);
                lyn_param::kYoloParam.yolo_type = lyn_param::EYoloType::yolov5;
            }
        }
        else if (name == DEVICE_ID_KEY) {
            uint32_t new_id = static_cast<uint32_t>(value.Get<int>());
            if (new_id != deviceId_) {
                deviceId_            = new_id;
                needs_reconfiguration = true;
            }
        }
        else if (name == DRAW_DETECTIONS_KEY) {
            draw_detections_ = value.Get<bool>();
        }
        else { return false; }

        // Reconfigure if needed
        if (needs_reconfiguration) {
            // Try to reconfigure if we have enough information
            if (!model_path_.empty()) { InitLyn(); }
        }
        return true;
    }
    else {
        GST_WARNING("SetProperty err: can't find name or value is invaild!");
        return false;
    }
}

PropertyValue YolovXProcessor::GetProperty(const std::string& name) const {
    if (name == MODEL_PATH_KEY) { return PropertyValue(model_path_); }
    else if (name == CONFIG_THRESHOLD_KEY) {
        return PropertyValue(lyn_param::kYoloParam.score_threshold);
    }
    else if (name == NMS_THRESHOLD_KEY) {
        return PropertyValue(lyn_param::kYoloParam.nms_threshold);
    }
    else if (name == YOLO_TYPE_KEY) {
        return PropertyValue((int)lyn_param::kYoloParam.yolo_type);
    }
    else if (name == DEVICE_ID_KEY) {
        return PropertyValue(static_cast<int>(deviceId_));
    }
    else if (name == DRAW_DETECTIONS_KEY) {
        return PropertyValue(draw_detections_);
    }

    return PropertyValue(std::string(""));
}

bool YolovXProcessor::InitLyn() {
    bool init_res = true;

    if (!models_.empty()) { Close(); }
    // 创建上下文，在新建的线程调用api接口前需要设置上下文
    Environment::GetInstance()->createContext(
        deviceId_,
        [chipId = deviceId_, &init_res](lynStream_t, ErrorMsg&& ) {
            // std::cout << "stream error: " << msg.err_msg << " "
            //         << msg.err_module << " " << msg.err_code << " "
            //         << msg.err_function << endl;
            MY_PRINTF("chip %d got err and set quit flag.\n", chipId);
            init_res = false;
        });

    MY_PRINTF("chip thread started and created session with id %d.\n",
              deviceId_);

    // 加载模型
    for (size_t i = 0; i < MODEL_NUM; ++i) {
        models_.emplace_back(new Model(model_path_));
    }
    // 创建 stream
    for (size_t i = 0; i < MODEL_NUM; i++) {
        sendStreams_.emplace_back(new Stream());
        recvStreams_.emplace_back(new Stream());
    }
    return init_res;
}

void YolovXProcessor::Close() {
    std::vector<Detection>().swap(res_detect_);
    Environment::GetInstance()->setContext(deviceId_);
    // MY_PRINTF("Close<=================\r\n");
    for (size_t i = 0; i < sendStreams_.size(); i++) {
        sendStreams_[i]->wait_and_close();
        recvStreams_[i]->wait_and_close();
    }
    // MY_PRINTF("sendStreams_ and recvStreams_ wait_and_close\r\n");

    for (auto&& m : models_) { delete m; }
    // MY_PRINTF("delete models_\r\n");
    Environment::GetInstance()->destroyContext(deviceId_);
    // MY_PRINTF("destroyContext\r\n");
    // MY_PRINTF("end Close=================>\r\n");
}

void YolovXProcessor::Predict(GstVideoFrame& frame) {
    // CPUTimePoint e2eStart;
    frame_infer_ms_.store(0.0);
    frame_tile_count_.store(0);
    qImage_.open_queue();
    qInferResult_.open_queue();
    auto tensorInput = models_[0]->get_model_desc().input.at(0);
    // GST_WARNING("Predict begin");
    size_t modelWidth = tensorInput.dims.at(2);
    // size_t modelHeight = tensorInput.dims.at(1);

    // 预处理结束flag
    bool preProcExit = false;
    // 推理结束flag
    bool inferExit = false;
    // Result::GetInstance()->startE2E();
    // 滑窗步长计算
    size_t stride = std::round(modelWidth * 0.78125f);

    //
    int                       width    = GST_VIDEO_FRAME_WIDTH(&frame);
    int                       heigh    = GST_VIDEO_FRAME_HEIGHT(&frame);
    GstVideoFormat            format   = GST_VIDEO_FRAME_FORMAT(&frame);
    const GstVideoFormatInfo* info     = gst_video_format_get_info(format);  //
    gint                      channels = info->n_components;
    // channels = 3;
    Cutter  cutter(width, heigh, modelWidth, stride);
    cv::Mat origin(heigh, width, CV_MAKETYPE(CV_8U, channels),
                   GST_VIDEO_FRAME_PLANE_DATA(&frame, 0));
    // lynMemcpy(src_lyn.data.pointer(), p_data, width * heigh * 3,
    // ClientToServer);
    // CPUTimePoint lynMemcpyEnd;
    // MY_PRINTF("lynMemcpy time :: %f\n", getTimeInterval(lynMemcpyStart ,
    // lynMemcpyEnd));

    // 清空 res_detect_!!!
    std::vector<Detection>().swap(res_detect_);

    for (size_t i = 0; i < streamNum_; i++) {
        task_ipe_.emplace_back(async(launch::async, preProcessThread, deviceId_,
                                     std::ref(*models_[0]), std::ref(origin),
                                     std::ref(cutter), std::ref(qImage_)));
    }
    // 开启推理线程
    for (size_t i = 0; i < MODEL_NUM; i++) {
        task_infer_.emplace_back(
            async(launch::async, inferThread, deviceId_, std::ref(*models_[i]),
                  sendStreams_[i], recvStreams_[i], std::ref(qImage_),
                  std::ref(qInferResult_), std::ref(preProcExit),
                  std::ref(mtxPreProcExit_), std::ref(frame_infer_ms_),
                  std::ref(frame_tile_count_)));
    }
    // using namespace std::literals;
    // std::this_thread::sleep_for(400ms);
    // 开启后处理线程
    task_post_.emplace_back(async(
        launch::async, postProcessThread, deviceId_, std::ref(*models_[0]),
        std::ref(qInferResult_), std::ref(res_detect_), std::ref(inferExit),
        std::ref(mtxInferExit_)));
    for (auto&& task : task_ipe_) { task.wait(); }
    // MY_PRINTF("task_ipe finish<=================\r\n");
    {
        std::lock_guard<std::mutex> l(mtxPreProcExit_);
        preProcExit = true;
        if (qImage_.size() == 0) {
            // MY_PRINTF("qImage_.close()=================>\r\n");
            qImage_.close();
        }
    }

    for (auto&& task : task_infer_) { task.wait(); }
    // MY_PRINTF("task_infer finish<=================\r\n");
    {
        std::lock_guard<std::mutex> l(mtxInferExit_);
        inferExit = true;
        if (qInferResult_.size() == 0) {
            // MY_PRINTF("qInferResult_.close()=================>\r\n");
            qInferResult_.close();
        }
    }

    for (auto&& task : task_post_) { task.wait(); }
    // MY_PRINTF("qImage_.size():%d;\tqInferResult_.size():%d<=================\r\n",
    // (int)qImage_.size(), (int)qInferResult_.size()); MY_PRINTF("task_post
    // finish<=================\r\n");
    std::vector<std::future<void>>().swap(task_ipe_);
    std::vector<std::future<void>>().swap(task_infer_);
    std::vector<std::future<void>>().swap(task_post_);
    // task4::
    ProcessResults(res_detect_);
}

}  // namespace msf