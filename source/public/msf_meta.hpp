/* MSF Meta C++ Interface
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef __MSF_META_HPP__
#define __MSF_META_HPP__

#include "msf_export.hpp"
#include <string>
#include <cstddef>
#include <glib.h>
#include <gst/gstmeta.h>

G_BEGIN_DECLS

/* MSF Generic Meta Structure - 统一的 meta 容器 */
typedef struct _MsfGenericMeta MsfGenericMeta;

struct MSF_PUBLIC_API _MsfGenericMeta {
    GstMeta meta;           /* GStreamer 标准 meta 头（必须是第一个字段） */
    gpointer data;          /* 序列化后的数据指针 */
    gsize data_size;        /* 数据大小 */
};

G_END_DECLS


namespace msf {

/**
 * @brief C++ Meta 抽象基类
 * 
 * 所有自定义 meta 必须继承此接口，并实现序列化/反序列化方法
 */
class MSF_PUBLIC_API IMsfMeta {
public:
    virtual ~IMsfMeta() = default;
    
    /**
     * @brief 获取 meta 类型名称（用于注册和查找）
     */
    virtual std::string GetMetaType() const = 0;
    
    /**
     * @brief 序列化：将 C++ 对象序列化为字节流
     * @param out_size [out] 序列化后的数据大小
     * @return 新分配的内存指针（使用 g_malloc 分配，需要调用 Release 释放）
     * @note 返回 nullptr 表示序列化失败
     */
    virtual void* Serialize(size_t& out_size) const = 0;
    
    /**
     * @brief 反序列化：从字节流恢复 C++ 对象
     * @param data 序列化的数据指针
     * @param size 数据大小
     * @return true 成功，false 失败
     */
    virtual bool Deserialize(const void* data, size_t size) = 0;
    
    /**
     * @brief 释放 Serialize 分配的内存
     * @param data Serialize 返回的指针
     * @note 默认使用 g_free，如果使用其他分配器请重写此方法
     */
    virtual void Release(void* data) const {
        g_free(data);
    }

protected:
    IMsfMeta() = default;
    IMsfMeta(const IMsfMeta&) = default;
    IMsfMeta& operator=(const IMsfMeta&) = default;
    IMsfMeta(IMsfMeta&&) = default;
    IMsfMeta& operator=(IMsfMeta&&) = default;
};

} // namespace msf

#endif /* __MSF_META_HPP__ */

