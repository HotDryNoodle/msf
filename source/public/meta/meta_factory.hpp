/* MSF Meta Factory
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef __META_FACTORY_HPP__
#define __META_FACTORY_HPP__

#include "../msf_export.hpp"
#include "msf_meta.hpp"
// #include "msf_meta_base.h"
#include <optional>
#include <map>
#include <mutex>
#include <typeindex>
#include <memory>
#include <gst/gst.h>
#include <gst/video/video.h>

#include <glib.h>
// 如果GLib版本低于2.68，则定义g_memdup2
#if !GLIB_CHECK_VERSION(2, 68, 0)
static inline gpointer g_memdup2(gconstpointer mem, gsize byte_size) {
    return mem ? g_memdup(mem, byte_size) : NULL;
}
#endif

namespace msf {

/**
 * @brief Meta 工厂类（单例模式）
 * 
 * 提供线程安全的 meta 注册和管理机制
 * 使用静态方法实现便捷访问
 */
class MSF_API MetaFactory {
public:
    /**
     * @brief 获取单例实例（线程安全）
     * 使用 C++11 magic static 保证线程安全的懒初始化
     */
    static MetaFactory& GetInstance();
    
    /**
     * @brief 注册 meta 类型（线程安全）
     * @param meta_name Meta 类型名称
     * @param meta_info GStreamer meta info
     */
    template<typename MetaType>
    static void RegisterMeta(const std::string& meta_name, const GstMetaInfo* meta_info);
    
    /**
     * @brief 添加 meta 到 GstBuffer（静态方法，线程安全）
     * @param buffer 目标 buffer
     * @param meta C++ meta 对象
     * @return true 成功，false 失败
     */
    template<typename MetaType>
    static bool AddMetaToBuffer(GstBuffer* buffer, const MetaType& meta);
    
    /**
     * @brief 从 GstBuffer 获取 meta（静态方法，线程安全）
     * @param buffer 源 buffer
     * @return std::optional<MetaType> 成功返回 meta 对象，失败返回空
     */
    template<typename MetaType>
    static std::optional<MetaType> GetMetaFromBuffer(GstBuffer* buffer);
    
    /**
     * @brief 从 GstBuffer 移除 meta（静态方法，线程安全）
     * @param buffer 目标 buffer
     * @return true 成功，false 失败
     */
    template<typename MetaType>
    static bool RemoveMetaFromBuffer(GstBuffer* buffer);

private:
    MetaFactory() = default;
    ~MetaFactory() = default;
    
    // 禁止拷贝和移动
    MetaFactory(const MetaFactory&) = delete;
    MetaFactory& operator=(const MetaFactory&) = delete;
    MetaFactory(MetaFactory&&) = delete;
    MetaFactory& operator=(MetaFactory&&) = delete;
    
    // 获取 meta info（内部静态方法，线程安全）
    template<typename MetaType>
    static const GstMetaInfo* GetMetaInfoStatic();
    
    // 线程安全的注册表
    std::mutex registry_mutex_;
    std::map<std::type_index, const GstMetaInfo*> meta_info_map_;
    std::map<std::string, const GstMetaInfo*> meta_name_map_;
};

// ===== 模板方法实现 =====
template<typename MetaType>
void MetaFactory::RegisterMeta(const std::string& meta_name, const GstMetaInfo* meta_info) {
    auto& instance = GetInstance();
    std::lock_guard<std::mutex> lock(instance.registry_mutex_);
    
    std::type_index type_id(typeid(MetaType));
    instance.meta_info_map_[type_id] = meta_info;
    instance.meta_name_map_[meta_name] = meta_info;
    
    GST_INFO("Registered meta type: %s (%s)", meta_name.c_str(), typeid(MetaType).name());
}

template<typename MetaType>
const GstMetaInfo* MetaFactory::GetMetaInfoStatic() {
    auto& instance = GetInstance();
    std::lock_guard<std::mutex> lock(instance.registry_mutex_);
    
    std::type_index type_id(typeid(MetaType));
    auto it = instance.meta_info_map_.find(type_id);
    if (it != instance.meta_info_map_.end()) {
        return it->second;
    }
    
    GST_WARNING("Meta type not registered: %s", typeid(MetaType).name());
    return nullptr;
}

template<typename MetaType>
bool MetaFactory::AddMetaToBuffer(GstBuffer* buffer, const MetaType& meta) {
    static_assert(std::is_base_of<IMsfMeta, MetaType>::value, 
                  "MetaType must inherit from IMsfMeta");
    
    if (!buffer) {
        GST_WARNING("Cannot add meta to null buffer");
        return false;
    }
    
    const GstMetaInfo* meta_info = GetMetaInfoStatic<MetaType>();
    if (!meta_info) {
        GST_WARNING("Meta type not registered");
        return false;
    }
    
    // 序列化 C++ 对象
    size_t data_size = 0;
    void* data = meta.Serialize(data_size);
    if (!data || data_size == 0) {
        GST_WARNING("Failed to serialize meta");
        return false;
    }
    
    // 添加 meta 到 buffer
    MsfGenericMeta* gst_meta = (MsfGenericMeta*)gst_buffer_add_meta(buffer, meta_info, nullptr);
    if (!gst_meta) {
        meta.Release(data);
        GST_WARNING("Failed to add meta to buffer");
        return false;
    }
    
    // 设置数据
    gst_meta->data = data;
    gst_meta->data_size = data_size;
    
    return true;
}

template<typename MetaType>
std::optional<MetaType> MetaFactory::GetMetaFromBuffer(GstBuffer* buffer) {
    static_assert(std::is_base_of<IMsfMeta, MetaType>::value, 
                  "MetaType must inherit from IMsfMeta");
    
    if (!buffer) {
        return std::nullopt;
    }
    
    const GstMetaInfo* meta_info = GetMetaInfoStatic<MetaType>();
    if (!meta_info) {
        return std::nullopt;
    }
    
    // 从 buffer 获取 meta
    MsfGenericMeta* gst_meta = (MsfGenericMeta*)gst_buffer_get_meta(buffer, meta_info->api);
    if (!gst_meta || !gst_meta->data || gst_meta->data_size == 0) {
        return std::nullopt;
    }
    
    // 反序列化为 C++ 对象
    MetaType meta;
    if (!meta.Deserialize(gst_meta->data, gst_meta->data_size)) {
        GST_WARNING("Failed to deserialize meta");
        return std::nullopt;
    }
    
    return meta;
}

template<typename MetaType>
bool MetaFactory::RemoveMetaFromBuffer(GstBuffer* buffer) {
    static_assert(std::is_base_of<IMsfMeta, MetaType>::value, 
                  "MetaType must inherit from IMsfMeta");
    
    if (!buffer) {
        return false;
    }
    
    const GstMetaInfo* meta_info = GetMetaInfoStatic<MetaType>();
    if (!meta_info) {
        return false;
    }
    
    MsfGenericMeta* gst_meta = (MsfGenericMeta*)gst_buffer_get_meta(buffer, meta_info->api);
    if (!gst_meta) {
        return false;
    }
    
    return gst_buffer_remove_meta(buffer, &gst_meta->meta);
}

} // namespace msf

/**
 * @brief 定义并注册 MSF Meta 类型
 * @param CppMetaClass C++ Meta 类名（必须继承 IMsfMeta）
 * @param meta_name C 函数前缀（小写，如 detection_meta）
 * @param META_NAME 宏前缀（大写，如 DETECTION_META）
 */
#define DEFINE_MSF_META(CppMetaClass, meta_name, META_NAME) \
    \
    /* ========== C 层：GStreamer Meta API 类型 ========== */ \
    G_BEGIN_DECLS \
    \
    MSF_API GType meta_name##_api_get_type(void); \
    MSF_API const GstMetaInfo *meta_name##_get_info(void); \
    \
    G_END_DECLS \
    \
    /* ========== C 层：GStreamer Meta 实现 ========== */ \
    \
    /* API 类型注册 */ \
    MSF_API GType meta_name##_api_get_type(void) { \
        static GType type = 0; \
        if (g_once_init_enter(&type)) { \
            static const gchar *tags[] = { "video", "meta", #meta_name, NULL }; \
            GType _type = gst_meta_api_type_register(#meta_name "_api", tags); \
            g_once_init_leave(&type, _type); \
        } \
        return type; \
    } \
    \
    /* Meta 初始化函数 */ \
    static gboolean meta_name##_init(GstMeta *meta, gpointer /*params*/, GstBuffer* /*buffer*/) { \
        MsfGenericMeta *m = (MsfGenericMeta *)meta; \
        m->data = NULL; \
        m->data_size = 0; \
        return TRUE; \
    } \
    \
    /* Meta 释放函数 */ \
    static void meta_name##_free(GstMeta *meta, GstBuffer* /*buffer*/) { \
        MsfGenericMeta *m = (MsfGenericMeta *)meta; \
        if (m->data) { \
            g_free(m->data); \
            m->data = NULL; \
        } \
    } \
    \
    /* Meta Transform 函数 */ \
    static gboolean meta_name##_transform(GstBuffer *transbuf, GstMeta *meta, \
                                          GstBuffer* /*buffer*/, GQuark /*type8*/, gpointer /*data*/) { \
        MsfGenericMeta *src = (MsfGenericMeta *)meta; \
        MsfGenericMeta *dst = (MsfGenericMeta *)gst_buffer_add_meta( \
            transbuf, meta_name##_get_info(), NULL); \
        if (dst && src->data && src->data_size > 0) { \
            /* 深拷贝字节流 */ \
            dst->data = g_memdup2(src->data, src->data_size); \
            dst->data_size = src->data_size; \
        } \
        return dst != NULL; \
    } \
    \
    /* Meta Info 注册 */ \
    MSF_API const GstMetaInfo *meta_name##_get_info(void) { \
        static const GstMetaInfo *meta_info = NULL; \
        if (g_once_init_enter(&meta_info)) { \
            const GstMetaInfo *mi = gst_meta_register( \
                meta_name##_api_get_type(), \
                #meta_name "_impl", \
                sizeof(MsfGenericMeta), \
                meta_name##_init, \
                meta_name##_free, \
                meta_name##_transform \
            ); \
            g_once_init_leave(&meta_info, mi); \
        } \
        return meta_info; \
    } \
    \
    /* ========== C++ 层：自动注册到 MetaFactory ========== */ \
    namespace msf { \
        namespace meta_registrar{ \
            struct MetaRegistrar_##meta_name { \
                MetaRegistrar_##meta_name() { \
                    msf::MetaFactory::RegisterMeta<CppMetaClass>( \
                        #meta_name, meta_name##_get_info()); \
                } \
            }; \
            static MetaRegistrar_##meta_name meta_registrar_instance_##meta_name; \
        } \
    }

#endif /* __META_FACTORY_HPP__ */

