/* MSF Property System for Algorithm Processors
 * Copyright (C) 2025 MSF Project
 */
#pragma once

#include "msf_export.hpp"
#include <opencv2/opencv.hpp>
#include <gst/video/video.h>

namespace msf{
namespace util{
    
MSF_API cv::Mat ConvertGstFrameToMat(GstVideoFrame& frame);

MSF_API void ConvertMatToGstFrame(const cv::Mat& mat, GstVideoFrame& frame);

}
}