#include "unit.hpp"

namespace msf{
namespace util{ 

cv::Mat ConvertGstFrameToMat(GstVideoFrame& frame) {
    GstVideoFormat format = GST_VIDEO_FRAME_FORMAT(&frame);
    int width = GST_VIDEO_FRAME_WIDTH(&frame);
    int height = GST_VIDEO_FRAME_HEIGHT(&frame);
    
    cv::Mat result;
    
    switch (format) {
        case GST_VIDEO_FORMAT_RGB: {
            result = cv::Mat(height, width, CV_8UC3, GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                            GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
            break;
        }
        case GST_VIDEO_FORMAT_BGR: {
            result = cv::Mat(height, width, CV_8UC3, GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                            GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
            break;
        }
        case GST_VIDEO_FORMAT_GRAY8: {
            result = cv::Mat(height, width, CV_8UC1, GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                            GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
            break;
        }
        default:
            GST_ERROR("Unsupported video format for DeepSort: %s",
                      gst_video_format_to_string(format));
            result = cv::Mat::zeros(height, width, CV_8UC3);
            break;
    }
    
    return result;
}

void ConvertMatToGstFrame(const cv::Mat& mat, GstVideoFrame& frame) {
    GstVideoFormat format = GST_VIDEO_FRAME_FORMAT(&frame);
    int width = GST_VIDEO_FRAME_WIDTH(&frame);
    int height = GST_VIDEO_FRAME_HEIGHT(&frame);
    
    if (mat.cols != width || mat.rows != height) {
        GST_WARNING("Mat size mismatch: expected %dx%d, got %dx%d",
                    width, height, mat.cols, mat.rows);
        return;
    }
    // 获取 GstVideoFrame 的数据地址
    gpointer frame_data = GST_VIDEO_FRAME_PLANE_DATA(&frame, 0);
    
    // 检查 mat 的数据地址是否与 frame 的数据地址相同
    if (mat.data == frame_data) {
        GST_DEBUG("Mat and GstVideoFrame share the same data pointer, skipping copy");
        return;
    }
    switch (format) {
        case GST_VIDEO_FORMAT_RGB: {
            cv::Mat rgb_mat;
            cv::cvtColor(mat, rgb_mat, cv::COLOR_BGR2RGB);
            cv::Mat dst(height, width, CV_8UC3, GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                       GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
            rgb_mat.copyTo(dst);
            break;
        }
        case GST_VIDEO_FORMAT_BGR: {
            cv::Mat dst(height, width, CV_8UC3, GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                       GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
            mat.copyTo(dst);
            break;
        }
        case GST_VIDEO_FORMAT_GRAY8:{
            cv::Mat dst(height, width, CV_8UC1, GST_VIDEO_FRAME_PLANE_DATA(&frame, 0),
                       GST_VIDEO_FRAME_PLANE_STRIDE(&frame, 0));
            mat.copyTo(dst);
            break;
        }
        default:
            GST_WARNING("Unsupported video format for conversion: %s",
                        gst_video_format_to_string(format));
            break;
    }
}

}
}