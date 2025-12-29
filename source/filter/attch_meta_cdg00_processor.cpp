/* MSF Attach Meta CDG00 Processor Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "attch_meta_cdg00_processor.hpp"

#include <gst/gst.h>

#include <iomanip>
#include <sstream>
#include <string>
#include <vector>
#include <opencv2/opencv.hpp>

#include "meta/meta_cdg00_impl.hpp"
#include "meta/meta_factory.hpp"
#include "unit.hpp"
#include "msf_logger.hpp"

// Register as algorithm element
DEFINE_GST_ALGORITHM_ELEMENT_WITH_PROPERTIES(
    msf::AttchMetaCDG00Processor,
    "CDG00Overlay",
    CDG00Overlay,
    cdg00_overlay,
    CDG00_OVERLAY, 
    "Overlay CDG00 meta fields onto video frames",
    "Filter/Video/Effect",
    "Render CDG00 meta on video frame using OpenCV",
    "MSF Project"
);

namespace msf {

std::string FormatTimeStamp(const TimeStamp &ts) {
    std::ostringstream oss;
    oss << ts.sec << "." << std::setfill('0') << std::setw(6) << ts.usec;
    return oss.str();
}

std::string FormatGpsTime(const GPSTime &gps) {
    std::ostringstream oss;
    oss << "week=" << gps.week << ", sec=" << gps.sec;
    return oss.str();
}

bool AttchMetaCDG00Processor::SetInfo(GstVideoInfo &in_info,
                                      GstVideoInfo &out_info) {
    // 输出指定为 BGR（3通道灰度图，支持彩色文字）
    if ((GST_VIDEO_INFO_FORMAT(&in_info) != GST_VIDEO_INFO_FORMAT(&out_info)) ||
        (out_info.size != in_info.size ) )
    {
        GST_WARNING("Invalid in_format:%s\tout_format:%s", 
            gst_video_format_to_string(GST_VIDEO_INFO_FORMAT(&in_info)),
            gst_video_format_to_string(GST_VIDEO_INFO_FORMAT(&out_info)));
        return false;
    }
    return true;
}

GstFlowReturn AttchMetaCDG00Processor::ProcessFrame(GstVideoFrame&,
                                                    GstVideoFrame&) {    
    return GST_FLOW_ERROR;
}

GstFlowReturn AttchMetaCDG00Processor::ProcessFrameIp(GstVideoFrame &frame) {
    if (!enabled_) {
        return GST_FLOW_OK;
    }
    GstBuffer *buffer = frame.buffer;
    if (!buffer) {
        GST_WARNING("Frame buffer is null in AttchMetaCDG00Processor");
        return GST_FLOW_OK;
    }
    auto meta_opt = MetaFactory::GetMetaFromBuffer<MetaCDG00Impl>(buffer);
    if (!meta_opt.has_value()) {
        // 没有 CDG00 meta，直接透传
        return GST_FLOW_OK;
    }
    const CDG00Parameter &param = meta_opt->params[0];
    cv::Mat mat_input = util::ConvertGstFrameToMat(frame);
    if (mat_input.empty()) {
        GST_ERROR("Failed to convert GstVideoFrame to cv::Mat");
        return GST_FLOW_ERROR;
    }
    
    // 根据输入格式选择文字颜色
    cv::Scalar color_basic, color_detail;
    if (mat_input.channels() == 1) {
        // 灰度图：使用白色文字以便清晰可见
        color_basic = cv::Scalar(255);
        color_detail = cv::Scalar(200);
    } else {
        // 彩色图：使用彩色文字
        color_basic = cv::Scalar(0, 255, 255);   // 黄色
        color_detail = cv::Scalar(0, 255, 0);    // 绿色
    }

    std::vector<std::string> left_lines;
    left_lines.emplace_back("CDG00 FRAME HEADE META"); 

    {
        std::ostringstream oss;
        oss << "channel_id: 0x" << std::hex << std::uppercase
            << std::setw(2) << std::setfill('0')
            << static_cast<int>(param.channel_id);
        left_lines.emplace_back(oss.str());
    }

    {
        std::ostringstream oss; 
        oss << "strip_num: " << std::hex << std::uppercase
            << std::setw(2) << std::setfill('0')
            << static_cast<int>(param.strip_num);
        left_lines.emplace_back(oss.str());
    }

    {
        std::ostringstream oss;
        oss << "row_num: " << param.row_num;
        left_lines.emplace_back(oss.str());
    }

    {
        std::ostringstream oss;
        oss << "time_sync: 0x" << std::hex << std::uppercase
            << std::setw(2) << std::setfill('0')
            << static_cast<int>(param.time_sync_status);
        left_lines.emplace_back(oss.str());
    }

    {
        std::ostringstream oss;
        oss << "expose_time_ns: " << param.expose_time_ns;
        left_lines.emplace_back(oss.str());
    }

    // 右侧详细信息
    std::vector<std::string> right_lines;
    if (show_detail_) {
        {
            std::ostringstream oss;
            oss << "camera_time: " << FormatTimeStamp(param.camera_time);
            right_lines.emplace_back(oss.str());
        }

        right_lines.emplace_back("gps_time: " + FormatGpsTime(param.gps_time));

        {
            std::ostringstream oss;
            oss << "lla: [" << param.lla[0] << ", "
                << param.lla[1] << ", "
                << param.lla[2] << "]";
            right_lines.emplace_back(oss.str());
        }

        {
            std::ostringstream oss;
            oss << "velocity: [" << param.velocity[0] << ", "
                << param.velocity[1] << ", "
                << param.velocity[2] << "]";
            right_lines.emplace_back(oss.str());
        }

        {
            std::ostringstream oss;
            oss << "attitude: [" << param.attitude[0] << ", "
                << param.attitude[1] << ", "
                << param.attitude[2] << "]";
            right_lines.emplace_back(oss.str());
        }
    }

    int line_height = static_cast<int>(40 * font_scale_);
    if (line_height <= 0) {
        line_height = 20;
    }

    int y = static_cast<int>(40 * font_scale_);
    int x_left = 20;
    int x_right = mat_input.cols / 2 + 20;
    // 左侧绘制
    for (const auto &line : left_lines) {
        cv::putText(mat_input,
                    line,
                    cv::Point(x_left, y),
                    cv::FONT_HERSHEY_SIMPLEX,
                    font_scale_,
                    color_basic,
                    thickness_,
                    cv::LINE_AA);
        y += line_height;
    }

    // 右侧绘制
    if (!right_lines.empty()) {
        int y_right = static_cast<int>(40 * 2 * font_scale_);
        for (const auto &line : right_lines) {
            cv::putText(mat_input,
                        line,
                        cv::Point(x_right, y_right),
                        cv::FONT_HERSHEY_SIMPLEX,
                        font_scale_,
                        color_detail,
                        thickness_,
                        cv::LINE_AA);
            y_right += line_height;
        }
    }

    // 写回到帧
    util::ConvertMatToGstFrame(mat_input, frame);
    return GST_FLOW_OK;
}

PropertyDefinitions AttchMetaCDG00Processor::GetPropertyDefinitions() const {
    PropertyDefinitions defs;

    defs.emplace_back(
        "enabled",
        PROPERTY_TYPE_BOOLEAN,
        PropertyValue(true),
        "Enable or disable CDG00 overlay");

    defs.emplace_back(
        "show-detail",
        PROPERTY_TYPE_BOOLEAN,
        PropertyValue(true),
        "Show detailed CDG00 fields on the right side");

    PropertyDefinition font_scale_def(
        "font-scale",
        PROPERTY_TYPE_INTEGER,
        PropertyValue(6),
        "Font scale * 10 (e.g. 6 means 0.6)");
    font_scale_def.min_value = Optional<PropertyValue>(PropertyValue(1));
    font_scale_def.max_value = Optional<PropertyValue>(PropertyValue(30));
    defs.emplace_back(font_scale_def);

    PropertyDefinition thickness_def(
        "font-thickness",
        PROPERTY_TYPE_INTEGER,
        PropertyValue(1),
        "Thickness of overlay text");
    thickness_def.min_value = Optional<PropertyValue>(PropertyValue(1));
    thickness_def.max_value = Optional<PropertyValue>(PropertyValue(5));
    defs.emplace_back(thickness_def);

    return defs;
}

bool AttchMetaCDG00Processor::SetProperty(const std::string &name,
                                          const PropertyValue &value) {
    if (name == "enabled") {
        enabled_ = value.Get<bool>();
    } else if (name == "show-detail") {
        show_detail_ = value.Get<bool>();
    } else if (name == "font-scale") {
        int scaled = value.Get<int>();
        if (scaled < 1) {
            scaled = 1;
        }
        if (scaled > 30) {
        scaled = 30;
        }
        font_scale_ = static_cast<double>(scaled) / 10.0;
    } else if (name == "font-thickness") {
        int t = value.Get<int>();
        if (t < 1) {
            t = 1;
        }
        if (t > 5) {
            t = 5;
        }
        thickness_ = t;
    } else {
        return false;
    }

    return true;
}

PropertyValue AttchMetaCDG00Processor::GetProperty(
    const std::string &name) const {
    if (name == "enabled") {
        return PropertyValue(enabled_);
    }
    if (name == "show-detail") {
        return PropertyValue(show_detail_);
    }
    if (name == "font-scale") {
        int scaled = static_cast<int>(font_scale_ * 10.0);
        return PropertyValue(scaled);
    }
    if (name == "font-thickness") {
        return PropertyValue(thickness_);
    }

    return PropertyValue(std::string(""));
}

}  // namespace msf
