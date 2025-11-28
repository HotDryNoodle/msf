/* MSF TrackingMeta C++ Implementation
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef __TRACKING_META_IMPL_HPP__
#define __TRACKING_META_IMPL_HPP__

#include "msf_export.hpp"
#include "msf_meta.hpp"
#include <vector>
#include <cstring>
#include <gst/gst.h>

namespace msf {

/**
 * @brief 跟踪对象结构（POD类型，便于序列化）
 */
struct MSF_PUBLIC_API TrackingObject {
    int track_id;           // 跟踪ID
    float bbox[4];          // 边界框 [x, y, width, height]
    float confidence;       // 置信度
    int class_id;          // 类别ID
    char class_name[64];   // 类别名称（固定大小，便于序列化）
    
    TrackingObject() 
        : track_id(-1), confidence(0.0f), class_id(-1) {
        bbox[0] = bbox[1] = bbox[2] = bbox[3] = 0.0f;
        class_name[0] = '\0';
    }
    
    TrackingObject(int id, float x, float y, float w, float h, 
                   float conf, int cls_id, const char* cls_name)
        : track_id(id), confidence(conf), class_id(cls_id) {
        bbox[0] = x;
        bbox[1] = y;
        bbox[2] = w;
        bbox[3] = h;
        if (cls_name) {
            strncpy(class_name, cls_name, sizeof(class_name) - 1);
            class_name[sizeof(class_name) - 1] = '\0';
        } else {
            class_name[0] = '\0';
        }
    }
};

/**
 * @brief TrackingMeta C++ 实现类
 * 
 * 多目标跟踪元数据，包含所有跟踪对象的信息
 */
class MSF_PUBLIC_API MetaTrackingImpl : public IMsfMeta {
public:
    // 跟踪对象数量
    size_t tracked_count = 0;
    
    // 跟踪对象列表
    std::vector<TrackingObject> tracks;
    
    // 默认构造函数
    MetaTrackingImpl() = default;
    virtual ~MetaTrackingImpl() = default;
    
    // 拷贝和移动
    MetaTrackingImpl(const MetaTrackingImpl&) = default;
    MetaTrackingImpl& operator=(const MetaTrackingImpl&) = default;
    MetaTrackingImpl(MetaTrackingImpl&&) = default;
    MetaTrackingImpl& operator=(MetaTrackingImpl&&) = default;
    
    // IMsfMeta 接口实现
    std::string GetMetaType() const override {
        return "meta_tracking";
    }
    
    /**
     * @brief 序列化为字节流
     * 
     * 序列化格式：
     * - tracked_count: sizeof(size_t)
     * - tracks: tracked_count * sizeof(TrackingObject)
     */
    void* Serialize(size_t& out_size) const override {
        // 计算需要的大小
        out_size = sizeof(size_t) +                           // tracked_count
                   tracks.size() * sizeof(TrackingObject);    // tracks array
        
        // 分配内存（使用 g_malloc）
        guint8* buffer = (guint8*)g_malloc(out_size);
        if (!buffer) return nullptr;
        
        guint8* ptr = buffer;
        
        // 序列化 tracked_count
        std::memcpy(ptr, &tracked_count, sizeof(size_t));
        ptr += sizeof(size_t);
        
        // 序列化 tracks
        if (tracked_count > 0 && !tracks.empty()) {
            std::memcpy(ptr, tracks.data(), tracks.size() * sizeof(TrackingObject));
            ptr += tracks.size() * sizeof(TrackingObject);
        }
        
        return buffer;
    }
    
    /**
     * @brief 从字节流反序列化
     */
    bool Deserialize(const void* data, size_t size) override {
        if (!data || size == 0) return false;
        
        const guint8* ptr = (const guint8*)data;
        const guint8* end = ptr + size;
        
        // 反序列化 tracked_count
        if (ptr + sizeof(size_t) > end) return false;
        std::memcpy(&tracked_count, ptr, sizeof(size_t));
        ptr += sizeof(size_t);
        
        // 反序列化 tracks
        if (tracked_count > 0) {
            size_t expected_size = tracked_count * sizeof(TrackingObject);
            if (ptr + expected_size > end) return false;
            
            tracks.resize(tracked_count);
            std::memcpy(tracks.data(), ptr, expected_size);
            ptr += expected_size;
        } else {
            tracks.clear();
        }
        
        return true;
    }
    
    // 使用默认的 Release（g_free）
};

} // namespace msf

#endif /* __TRACKING_META_IMPL_HPP__ */

