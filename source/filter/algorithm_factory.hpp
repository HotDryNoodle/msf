/* MSF Algorithm Factory - Singleton pattern for managing algorithm processors
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef __ALGORITHM_FACTORY_HPP__
#define __ALGORITHM_FACTORY_HPP__

#include "algorithm_processor.hpp"
#include <memory>
#include <string>
#include <vector>
#include <map>
#include <functional>
#include <mutex>

namespace msf {

// Creator function type for creating algorithm processors
using CreatorFunc = std::function<std::unique_ptr<IAlgorithmProcessor>()>;

// GStreamer元素信息结构
struct GstElementInfo {
    std::string element_name;        // GStreamer元素名称
    std::string long_name;           // 长名称
    std::string classification;      // 分类 (如 "Filter/Video/Effect")
    std::string description;         // 描述
    std::string author;              // 作者
    GType (*get_type_func)(void);    // 获取GType的函数指针
    
    GstElementInfo() : get_type_func(nullptr) {}
    GstElementInfo(const std::string& name, const std::string& long_name, 
                   const std::string& classification, const std::string& description, 
                   const std::string& author, GType (*type_func)(void))
        : element_name(name), long_name(long_name), classification(classification),
          description(description), author(author), get_type_func(type_func) {}
};

// Algorithm Factory - Singleton pattern
class AlgorithmFactory {
public:
    // Get singleton instance
    static AlgorithmFactory& GetInstance();
    
    // Register an algorithm type with its creator function
    void RegisterType(const std::string& name, CreatorFunc creator);
    
    // 注册带有GStreamer元素信息的算法类型
    void RegisterTypeWithElement(const std::string& name, CreatorFunc creator, 
                                const GstElementInfo& element_info);
    
    // Create a processor instance by type name
    std::unique_ptr<IAlgorithmProcessor> CreateProcessor(const std::string& type_name);
    
    // Check if a type is registered
    bool IsRegistered(const std::string& type_name) const;
    
    // Get list of registered types
    std::vector<std::string> GetRegisteredTypes() const;
    
    // 获取所有注册的GStreamer元素信息
    std::vector<GstElementInfo> GetGstElementInfos() const;
    
    // 根据算法类型名获取对应的GStreamer元素信息
    GstElementInfo GetGstElementInfo(const std::string& type_name) const;
    
    // 自动注册所有GStreamer元素到插件
    bool RegisterAllGstElements(GstPlugin* plugin);
    
    // Clear all registered types (mainly for testing)
    void ClearRegistrations();
    
    // Get registration count
    size_t GetRegistrationCount() const;

private:
    // Private constructor for singleton
    AlgorithmFactory() = default;
    
    // Non-copyable
    AlgorithmFactory(const AlgorithmFactory&) = delete;
    AlgorithmFactory& operator=(const AlgorithmFactory&) = delete;
    
    // Non-movable
    AlgorithmFactory(AlgorithmFactory&&) = delete;
    AlgorithmFactory& operator=(AlgorithmFactory&&) = delete;
    
    // Thread-safe access to registry
    mutable std::mutex registry_mutex_;
    std::map<std::string, CreatorFunc> registered_types_;
    std::map<std::string, GstElementInfo> gst_element_infos_;  // 存储GStreamer元素信息
};

// 带GStreamer元素信息的自动注册类
template<typename ProcessorType>
class GstAlgorithmRegistrar {
public:
    GstAlgorithmRegistrar(const std::string& type_name, const std::string& element_name,
                         const std::string& long_name, const std::string& classification,
                         const std::string& description, const std::string& author,
                         GType (*get_type_func)(void)) {
        GstElementInfo info(element_name, long_name, classification, description, author, get_type_func);
        
        AlgorithmFactory::GetInstance().RegisterTypeWithElement(
            type_name,
            []() -> std::unique_ptr<IAlgorithmProcessor> {
                return std::make_unique<ProcessorType>();
            },
            info
        );
    }
};

} // namespace msf

// 超级简化宏：完全自动生成GStreamer元素和注册代码
// 参数说明：
// ProcessorClass: 处理器类名 (如 msf::ImageFilterTestProcessor)
// TypeName: 算法类型名 (如 "imagefiltertest") 
// ElementClassName: GStreamer元素类名 (如 ImageFilterTest)
// element_name: 小写元素名 (如 image_filter_test)
// ELEMENT_NAME: 大写元素名 (如 IMAGE_FILTER_TEST)
// LongName: 显示名称 (如 "Image Filter Test")
// Classification: 分类 (如 "Filter/Video/Effect") 
// Description: 描述
// Author: 作者
#define DEFINE_GST_ALGORITHM_ELEMENT(ProcessorClass, TypeName, ElementClassName, element_name, ELEMENT_NAME, LongName, Classification, Description, Author) \
    /* GStreamer 元素类型声明 */ \
    G_BEGIN_DECLS \
    \
    struct _##ElementClassName { \
        AlgorithmElement parent; \
    }; \
    \
    GType element_name##_get_type(void); \
    G_DECLARE_FINAL_TYPE(ElementClassName, element_name, MSF, ELEMENT_NAME, AlgorithmElement) \
    \
    G_END_DECLS \
    \
    /* GStreamer 元素实现 */ \
    GST_DEBUG_CATEGORY_STATIC(element_name##_debug); \
    \
    G_DEFINE_TYPE_WITH_CODE(ElementClassName, element_name, GST_TYPE_ALGORITHM_ELEMENT, \
        GST_DEBUG_CATEGORY_INIT(element_name##_debug, TypeName, 0, Description)); \
    \
    static void element_name##_class_init(ElementClassName##Class *klass) { \
        GstElementClass *element_class = GST_ELEMENT_CLASS(klass); \
        gst_element_class_set_static_metadata(element_class, LongName, Classification, Description, Author); \
    } \
    \
    static void element_name##_init(ElementClassName *filter) { \
        g_object_set(filter, "algorithm-type", TypeName, NULL); \
    } \
    \
    /* 自动注册到工厂 */ \
    namespace { \
        static msf::GstAlgorithmRegistrar<ProcessorClass> \
            gst_registrar_instance(TypeName, TypeName, LongName, Classification, Description, Author, element_name##_get_type); \
    }

// 兼容性宏：高级注册（需要手动提供GType函数）
#define REGISTER_GST_ALGORITHM(ProcessorClass, TypeName, ElementName, LongName, Classification, Description, Author, GetTypeFunc) \
    namespace { \
        static msf::GstAlgorithmRegistrar<ProcessorClass> \
            gst_registrar_instance(TypeName, ElementName, LongName, Classification, Description, Author, GetTypeFunc); \
    }

//==============================================================================
// Property System Helper Functions
//==============================================================================

// Convert PropertyValue to GValue
inline void ConvertPropertyValueToGValue(const msf::PropertyValue& prop_value, GValue* gvalue) {
    // Reset GValue if it's already initialized
    if (G_VALUE_TYPE(gvalue) != 0) {
        g_value_unset(gvalue);
    }
    
    switch (prop_value.GetType()) {
        case msf::PROPERTY_TYPE_STRING:
            g_value_init(gvalue, G_TYPE_STRING);
            g_value_set_string(gvalue, prop_value.Get<std::string>().c_str());
            break;
        case msf::PROPERTY_TYPE_INTEGER:
            g_value_init(gvalue, G_TYPE_INT);
            g_value_set_int(gvalue, prop_value.Get<int>());
            break;
        case msf::PROPERTY_TYPE_FLOAT:
            g_value_init(gvalue, G_TYPE_FLOAT);
            g_value_set_float(gvalue, prop_value.Get<float>());
            break;
        case msf::PROPERTY_TYPE_BOOLEAN:
            g_value_init(gvalue, G_TYPE_BOOLEAN);
            g_value_set_boolean(gvalue, prop_value.Get<bool>());
            break;
    }
}

// Convert GValue to PropertyValue
inline msf::PropertyValue ConvertGValueToPropertyValue(const GValue* gvalue, msf::PropertyType expected_type) {
    switch (expected_type) {
        case msf::PROPERTY_TYPE_STRING:
            if (G_VALUE_HOLDS_STRING(gvalue)) {
                const char* str_val = g_value_get_string(gvalue);
                return msf::PropertyValue(str_val ? std::string(str_val) : std::string(""));
            }
            break;
        case msf::PROPERTY_TYPE_INTEGER:
            if (G_VALUE_HOLDS_INT(gvalue)) {
                return msf::PropertyValue(g_value_get_int(gvalue));
            }
            break;
        case msf::PROPERTY_TYPE_FLOAT:
            if (G_VALUE_HOLDS_FLOAT(gvalue)) {
                return msf::PropertyValue(g_value_get_float(gvalue));
            }
            break;
        case msf::PROPERTY_TYPE_BOOLEAN:
            if (G_VALUE_HOLDS_BOOLEAN(gvalue)) {
                return msf::PropertyValue(static_cast<bool>(g_value_get_boolean(gvalue)));
            }
            break;
    }
    // Return default value if conversion fails
    return msf::PropertyValue(std::string(""));
}

// Convert PropertyDefinition to GParamSpec
inline GParamSpec* CreateGParamSpecFromDefinition(const msf::PropertyDefinition& def) {
    switch (def.type) {
        case msf::PROPERTY_TYPE_STRING: {
            std::string default_str_value = def.default_value.Get<std::string>();
            return g_param_spec_string(def.name.c_str(), def.name.c_str(), def.description.c_str(),
                                     default_str_value.c_str(), G_PARAM_READWRITE);
        }
        case msf::PROPERTY_TYPE_INTEGER: {
            int min_val = def.min_value.has_value() ? def.min_value->Get<int>() : G_MININT;
            int max_val = def.max_value.has_value() ? def.max_value->Get<int>() : G_MAXINT;
            int default_val = def.default_value.Get<int>();
            return g_param_spec_int(def.name.c_str(), def.name.c_str(), def.description.c_str(),
                                  min_val, max_val, default_val, G_PARAM_READWRITE);
        }
        case msf::PROPERTY_TYPE_FLOAT: {
            float min_val = def.min_value.has_value() ? def.min_value->Get<float>() : -G_MAXFLOAT;
            float max_val = def.max_value.has_value() ? def.max_value->Get<float>() : G_MAXFLOAT;
            float default_val = def.default_value.Get<float>();
            return g_param_spec_float(def.name.c_str(), def.name.c_str(), def.description.c_str(),
                                    min_val, max_val, default_val, G_PARAM_READWRITE);
        }
        case msf::PROPERTY_TYPE_BOOLEAN: {
            gboolean default_val = def.default_value.Get<bool>() ? TRUE : FALSE;
            return g_param_spec_boolean(def.name.c_str(), def.name.c_str(), def.description.c_str(),
                                      default_val, G_PARAM_READWRITE);
        }
        default:
            return nullptr;
    }
}

// Template function declared in algorithm_element.hpp

//==============================================================================
// Enhanced Macro with Property Support
//==============================================================================

#define DEFINE_GST_ALGORITHM_ELEMENT_WITH_PROPERTIES(ProcessorClass, TypeName, ElementClassName, element_name, ELEMENT_NAME, LongName, Classification, Description, Author) \
    /* Property enum generation */ \
    enum { \
        PROP_0, \
        /* Dynamic properties will be added starting from PROP_DYNAMIC_BASE */ \
        PROP_DYNAMIC_BASE = 1000 \
    }; \
    \
    /* GStreamer element type declaration */ \
    G_BEGIN_DECLS \
    \
    struct _##ElementClassName { \
        AlgorithmElement parent; \
    }; \
    \
    GType element_name##_get_type(void); \
    G_DECLARE_FINAL_TYPE(ElementClassName, element_name, MSF, ELEMENT_NAME, AlgorithmElement) \
    \
    G_END_DECLS \
    \
    /* Property set function */ \
    static void element_name##_set_property(GObject* object, guint prop_id, const GValue* value, GParamSpec* pspec) { \
        auto* element = MSF_##ELEMENT_NAME(object); \
        auto* processor = msf::GetProcessorFromElement<ProcessorClass>(element); \
        if (!processor) return; \
        \
        if (prop_id >= PROP_DYNAMIC_BASE) { \
            /* Get property name from pspec */ \
            const gchar* prop_name = g_param_spec_get_name(pspec); \
            if (prop_name) { \
                msf::PropertyType prop_type = msf::PROPERTY_TYPE_STRING; \
                switch (G_VALUE_TYPE(value)) { \
                    case G_TYPE_STRING: prop_type = msf::PROPERTY_TYPE_STRING; break; \
                    case G_TYPE_INT: prop_type = msf::PROPERTY_TYPE_INTEGER; break; \
                    case G_TYPE_FLOAT: prop_type = msf::PROPERTY_TYPE_FLOAT; break; \
                    case G_TYPE_BOOLEAN: prop_type = msf::PROPERTY_TYPE_BOOLEAN; break; \
                } \
                msf::PropertyValue prop_value = ConvertGValueToPropertyValue(value, prop_type); \
                processor->SetProperty(std::string(prop_name), prop_value); \
            } \
        } else { \
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec); \
        } \
    } \
    \
    /* Property get function */ \
    static void element_name##_get_property(GObject* object, guint prop_id, GValue* value, GParamSpec* pspec) { \
        auto* element = MSF_##ELEMENT_NAME(object); \
        auto* processor = msf::GetProcessorFromElement<ProcessorClass>(element); \
        if (!processor) return; \
        \
        if (prop_id >= PROP_DYNAMIC_BASE) { \
            /* Get property name from pspec */ \
            const gchar* prop_name = g_param_spec_get_name(pspec); \
            if (prop_name) { \
                msf::PropertyValue prop_value = processor->GetProperty(std::string(prop_name)); \
                ConvertPropertyValueToGValue(prop_value, value); \
            } \
        } else { \
            G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec); \
        } \
    } \
    \
    /* Class init function with automatic property installation */ \
    static void element_name##_class_init(ElementClassName##Class *klass) { \
        GstElementClass *element_class = GST_ELEMENT_CLASS(klass); \
        GObjectClass *gobject_class = G_OBJECT_CLASS(klass); \
        \
        gst_element_class_set_static_metadata(element_class, LongName, Classification, Description, Author); \
        \
        gobject_class->set_property = element_name##_set_property; \
        gobject_class->get_property = element_name##_get_property; \
        \
        /* Automatically install properties from processor definition */ \
        guint prop_id = PROP_DYNAMIC_BASE; \
        \
        try { \
            /* Get cached property definitions (creates cache if needed) */ \
            msf::PropertyDefinitions definitions = \
                msf::AlgorithmElementImpl::GetCachedPropertyDefinitions<ProcessorClass>(TypeName); \
            GST_INFO("Auto-registering %zu properties for %s", definitions.size(), TypeName); \
            for (const auto& def : definitions) { \
                try { \
                    GParamSpec* pspec = CreateGParamSpecFromDefinition(def); \
                    if (pspec) { \
                        g_object_class_install_property(gobject_class, prop_id++, pspec); \
                        GST_DEBUG("  ✅ Registered property: %s (%s)", def.name.c_str(), \
                                 def.description.c_str()); \
                    } else { \
                        GST_WARNING("  ⚠️ Failed to create GParamSpec for property: %s", def.name.c_str()); \
                    } \
                } catch (const std::exception& e) { \
                    GST_ERROR("  ❌ Exception creating property '%s': %s", def.name.c_str(), e.what()); \
                    /* Continue with next property instead of breaking the loop */ \
                } \
            } \
            \
            GST_INFO("Successfully auto-registered %d properties for %s", \
                     prop_id - PROP_DYNAMIC_BASE, TypeName); \
                     \
        } catch (const std::exception& e) { \
            GST_ERROR("Failed to auto-register properties for %s: %s", TypeName, e.what()); \
            /* Fallback: install basic properties manually */ \
            g_object_class_install_property(gobject_class, prop_id++, \
                g_param_spec_string("model-path", "Model Path", "Path to the model file", \
                    "", (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS))); \
            g_object_class_install_property(gobject_class, prop_id++, \
                g_param_spec_boolean("enabled", "Enabled", "Enable processing", \
                    TRUE, (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS))); \
            GST_WARNING("Using fallback properties for %s", TypeName); \
        } \
    } \
    \
    /* Instance init function */ \
    static void element_name##_init(ElementClassName *element) { \
        g_object_set(element, "algorithm-type", TypeName, NULL); \
    } \
    \
    /* GStreamer type definition */ \
    GST_DEBUG_CATEGORY_STATIC(element_name##_debug); \
    \
    G_DEFINE_TYPE_WITH_CODE(ElementClassName, element_name, GST_TYPE_ALGORITHM_ELEMENT, \
        GST_DEBUG_CATEGORY_INIT(element_name##_debug, TypeName, 0, Description)); \
    \
    /* Auto registration */ \
    namespace { \
        static msf::GstAlgorithmRegistrar<ProcessorClass> \
            gst_registrar_instance_##element_name(TypeName, TypeName, LongName, Classification, Description, Author, element_name##_get_type); \
    }

#endif /* __ALGORITHM_FACTORY_HPP__ */

