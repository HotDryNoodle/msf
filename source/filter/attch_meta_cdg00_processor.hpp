/* MSF Attach Meta CDG00 Processor Interface
 * Copyright (C) 2025 MSF Project
 */

#ifndef __ATTCH_META_CDG00_PROCESSOR_HPP__
#define __ATTCH_META_CDG00_PROCESSOR_HPP__

#include <gst/gst.h>
#include <gst/video/video.h>

#include "algorithm_element.hpp" // 包含基类定义
#include "algorithm_factory.hpp" // 包含宏定义

namespace msf {

class AttchMetaCDG00Processor : public IAlgorithmProcessor {
  public:
    AttchMetaCDG00Processor() = default;
    ~AttchMetaCDG00Processor() override = default;

    GstFlowReturn ProcessFrame(GstVideoFrame &in_frame,
                               GstVideoFrame &out_frame) override;

    bool SupportsInPlace() const override {
        return true;
    }

    GstFlowReturn ProcessFrameIp(GstVideoFrame &frame) override;

    bool SetInfo(GstVideoInfo &in_info, GstVideoInfo &out_info) override;

    PropertyDefinitions GetPropertyDefinitions() const override;
    bool SetProperty(const std::string &name,
                     const PropertyValue &value) override;
    PropertyValue GetProperty(const std::string &name) const override;

  private:

    bool enabled_ = true;
    bool show_detail_ = true;
    double font_scale_ = 1.2;
    int thickness_ = 1;
};

}  // namespace msf

#endif  // __ATTCH_META_CDG00_PROCESSOR_HPP__


