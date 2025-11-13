/* MSF Property System for Algorithm Processors
 * Copyright (C) 2025 MSF Project
 */
#pragma once

#include <opencv2/opencv.hpp>
#include <gst/video/video.h>

namespace msf{
namespace util{
    
cv::Mat ConvertGstFrameToMat(GstVideoFrame& frame);

void ConvertMatToGstFrame(const cv::Mat& mat, GstVideoFrame& frame);

}
}