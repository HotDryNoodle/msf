/* MSF RsImageMeta C++ Implementation
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef __META_RSIMAGE_IMPL_HPP__
#define __META_RSIMAGE_IMPL_HPP__

#include "msf_export.hpp"
#include "msf_meta.hpp"
#include <array>
#include <string>
#include <cstring>
#include <gst/video/video.h>

namespace msf {

/**
 * @brief RsImageMeta C++ 实现类
 * 
 * 遥感图像元数据，包含地理信息、图像属性和传感器信息
 */
class MSF_PUBLIC_API MetaRsImageImpl : public IMsfMeta {
public:
    // 地理变换参数（6参数仿射变换）
    std::array<double, 6> geo_transform{};
    
    // 投影字符串（WKT格式）
    std::string projection;
    
    // 坐标系统
    std::string coordinate_system;
    
    // 图像属性
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t band_count = 0;
    uint32_t pixel_depth = 0;
    GstVideoFormat format = GST_VIDEO_FORMAT_UNKNOWN;
    
    // 传感器信息
    std::string sensor_name;
    std::string satellite_name;
    GstClockTime acquisition_time = GST_CLOCK_TIME_NONE;
    
    // 默认构造函数
    MetaRsImageImpl() = default;
    virtual ~MetaRsImageImpl() = default;
    
    // 拷贝和移动
    MetaRsImageImpl(const MetaRsImageImpl&) = default;
    MetaRsImageImpl& operator=(const MetaRsImageImpl&) = default;
    MetaRsImageImpl(MetaRsImageImpl&&) = default;
    MetaRsImageImpl& operator=(MetaRsImageImpl&&) = default;
    
    // IMsfMeta 接口实现
    std::string GetMetaType() const override {
        return "meta_rs_image_v2";
    }
    
    /**
     * @brief 序列化为字节流
     * 
     * 序列化格式：
     * - geo_transform: 6 * sizeof(double)
     * - projection: 4 bytes (length) + string data
     * - coordinate_system: 4 bytes (length) + string data
     * - width, height, band_count, pixel_depth, format: fixed size
     * - sensor_name: 4 bytes (length) + string data
     * - satellite_name: 4 bytes (length) + string data
     * - acquisition_time: sizeof(GstClockTime)
     */
    void* Serialize(size_t& out_size) const override {
        // 计算需要的大小
        out_size = sizeof(geo_transform) +
                   sizeof(uint32_t) + projection.size() +
                   sizeof(uint32_t) + coordinate_system.size() +
                   sizeof(width) + sizeof(height) + sizeof(band_count) +
                   sizeof(pixel_depth) + sizeof(format) +
                   sizeof(uint32_t) + sensor_name.size() +
                   sizeof(uint32_t) + satellite_name.size() +
                   sizeof(acquisition_time);
        
        // 分配内存（使用 g_malloc）
        guint8* buffer = (guint8*)g_malloc(out_size);
        if (!buffer) return nullptr;
        
        guint8* ptr = buffer;
        
        // 序列化 geo_transform
        std::memcpy(ptr, geo_transform.data(), sizeof(geo_transform));
        ptr += sizeof(geo_transform);
        
        // 序列化 projection
        uint32_t proj_len = projection.size();
        std::memcpy(ptr, &proj_len, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (proj_len > 0) {
            std::memcpy(ptr, projection.data(), proj_len);
            ptr += proj_len;
        }
        
        // 序列化 coordinate_system
        uint32_t coord_len = coordinate_system.size();
        std::memcpy(ptr, &coord_len, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (coord_len > 0) {
            std::memcpy(ptr, coordinate_system.data(), coord_len);
            ptr += coord_len;
        }
        
        // 序列化图像属性
        std::memcpy(ptr, &width, sizeof(width));
        ptr += sizeof(width);
        std::memcpy(ptr, &height, sizeof(height));
        ptr += sizeof(height);
        std::memcpy(ptr, &band_count, sizeof(band_count));
        ptr += sizeof(band_count);
        std::memcpy(ptr, &pixel_depth, sizeof(pixel_depth));
        ptr += sizeof(pixel_depth);
        std::memcpy(ptr, &format, sizeof(format));
        ptr += sizeof(format);
        
        // 序列化 sensor_name
        uint32_t sensor_len = sensor_name.size();
        std::memcpy(ptr, &sensor_len, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (sensor_len > 0) {
            std::memcpy(ptr, sensor_name.data(), sensor_len);
            ptr += sensor_len;
        }
        
        // 序列化 satellite_name
        uint32_t sat_len = satellite_name.size();
        std::memcpy(ptr, &sat_len, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (sat_len > 0) {
            std::memcpy(ptr, satellite_name.data(), sat_len);
            ptr += sat_len;
        }
        
        // 序列化 acquisition_time
        std::memcpy(ptr, &acquisition_time, sizeof(acquisition_time));
        ptr += sizeof(acquisition_time);
        
        return buffer;
    }
    
    /**
     * @brief 从字节流反序列化
     */
    bool Deserialize(const void* data, size_t size) override {
        if (!data || size == 0) return false;
        
        const guint8* ptr = (const guint8*)data;
        const guint8* end = ptr + size;
        
        // 反序列化 geo_transform
        if (ptr + sizeof(geo_transform) > end) return false;
        std::memcpy(geo_transform.data(), ptr, sizeof(geo_transform));
        ptr += sizeof(geo_transform);
        
        // 反序列化 projection
        if (ptr + sizeof(uint32_t) > end) return false;
        uint32_t proj_len;
        std::memcpy(&proj_len, ptr, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (proj_len > 0) {
            if (ptr + proj_len > end) return false;
            projection.assign((const char*)ptr, proj_len);
            ptr += proj_len;
        }
        
        // 反序列化 coordinate_system
        if (ptr + sizeof(uint32_t) > end) return false;
        uint32_t coord_len;
        std::memcpy(&coord_len, ptr, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (coord_len > 0) {
            if (ptr + coord_len > end) return false;
            coordinate_system.assign((const char*)ptr, coord_len);
            ptr += coord_len;
        }
        
        // 反序列化图像属性
        if (ptr + sizeof(width) > end) return false;
        std::memcpy(&width, ptr, sizeof(width));
        ptr += sizeof(width);
        
        if (ptr + sizeof(height) > end) return false;
        std::memcpy(&height, ptr, sizeof(height));
        ptr += sizeof(height);
        
        if (ptr + sizeof(band_count) > end) return false;
        std::memcpy(&band_count, ptr, sizeof(band_count));
        ptr += sizeof(band_count);
        
        if (ptr + sizeof(pixel_depth) > end) return false;
        std::memcpy(&pixel_depth, ptr, sizeof(pixel_depth));
        ptr += sizeof(pixel_depth);
        
        if (ptr + sizeof(format) > end) return false;
        std::memcpy(&format, ptr, sizeof(format));
        ptr += sizeof(format);
        
        // 反序列化 sensor_name
        if (ptr + sizeof(uint32_t) > end) return false;
        uint32_t sensor_len;
        std::memcpy(&sensor_len, ptr, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (sensor_len > 0) {
            if (ptr + sensor_len > end) return false;
            sensor_name.assign((const char*)ptr, sensor_len);
            ptr += sensor_len;
        }
        
        // 反序列化 satellite_name
        if (ptr + sizeof(uint32_t) > end) return false;
        uint32_t sat_len;
        std::memcpy(&sat_len, ptr, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (sat_len > 0) {
            if (ptr + sat_len > end) return false;
            satellite_name.assign((const char*)ptr, sat_len);
            ptr += sat_len;
        }
        
        // 反序列化 acquisition_time
        if (ptr + sizeof(acquisition_time) > end) return false;
        std::memcpy(&acquisition_time, ptr, sizeof(acquisition_time));
        ptr += sizeof(acquisition_time);
        
        return true;
    }
};

} // namespace msf

#endif /* __meta_rs_image_IMPL_HPP__ */

