/* MSF TrackingMeta C++ Implementation
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef __CDG00_META_IMPL_HPP__
#define __CDG00_META_IMPL_HPP__

#include "msf_export.hpp"
#include "msf_meta.hpp"
#include <vector>
#include <cstring>
#include <gst/gst.h>

namespace msf {

struct MSF_PUBLIC_API TimeStamp {
    guint32 sec = 0;
    guint32 usec = 0;
};
struct MSF_PUBLIC_API GPSTime{
    guint16 week = 0; 
    guint32 sec = 0;
};

/**
 * @brief 跟踪对象结构（POD类型，便于序列化）
 */
typedef struct MSF_PUBLIC_API CDG00Parameter {
    // Line information 
    guint8 channel_id{0};    // 通道标识 0X11/0X12
    guint8 strip_num{0};     // 条带号
    guint32 row_num{0};      // 行号标识 (实际3字节)
    // ------ parameter every16 lines
    guint8 time_sync_status{0};    // 0X55->一致， 0XAA->不一致
    TimeStamp camera_time{0};      // 相机时间
    guint32 expose_time_ns{0};        // 曝光时间 ns
    
    GPSTime gps_time{0};           // GPS时间
    gfloat lla[3] = {.0f};         // 经度-纬度-高度
    gfloat velocity[3]={.0f};      // WGS84坐标系下的速度x-y-z
    gfloat attitude[3]={.0f};      // R-P-Y 转序3-2-1
}CDG00Parameter;

/**
 * @brief TrackingMeta C++ 实现类
 * 
 * 多目标跟踪元数据，包含所有跟踪对象的信息
 */
class MSF_PUBLIC_API MetaCDG00Impl : public IMsfMeta {
public:
     // 跟踪对象列表
    CDG00Parameter params[2];   // 头-尾 参数
    
    // 默认构造函数
    MetaCDG00Impl() = default;
    virtual ~MetaCDG00Impl() = default;
    
    // 拷贝和移动
    MetaCDG00Impl(const MetaCDG00Impl&) = default;
    MetaCDG00Impl& operator=(const MetaCDG00Impl&) = default;
    MetaCDG00Impl(MetaCDG00Impl&&) = default;
    MetaCDG00Impl& operator=(MetaCDG00Impl&&) = default;
    
    // IMsfMeta 接口实现
    std::string GetMetaType() const override {
        return "meta_cdg00";
    }
    
    /**
     * @brief 序列化为字节流
     * 
     * 序列化格式：
     * - CDG00Parameter[2]
     */
    void* Serialize(size_t& out_size) const override {
        // 计算需要的大小
        out_size = sizeof(params);    //  array
        
        // 分配内存（使用 g_malloc）
        guint8* buffer = (guint8*)g_malloc(out_size);
        if (!buffer) return nullptr;
        
        // 序列化 params
        std::memcpy(buffer, &params, out_size);
    
        return buffer;
    }
    
    /**
     * @brief 从字节流反序列化
     */
    bool Deserialize(const void* data, size_t size) override {
        if (!data || size == 0) return false;
        
        const guint8* ptr = (const guint8*)data;
        const guint8* end = ptr + size;
        
        // 反序列化 params
        if (ptr + sizeof(params) > end) return false;
        std::memcpy(&params, ptr, sizeof(params));
        return true;
    }
    
    // 使用默认的 Release（g_free）
};

} // namespace msf

#endif /* __TRACKING_META_IMPL_HPP__ */

