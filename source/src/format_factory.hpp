/**
 * @file format_factory.hpp
 * @brief Singleton factory for managing format readers
 * @copyright Copyright (C) 2025 MSF Project
 */

#ifndef MSF_FORMAT_FACTORY_HPP
#define MSF_FORMAT_FACTORY_HPP

#include "format_reader_interface.hpp"
#include <memory>
#include <string>
#include <vector>
#include <map>
#include <functional>
#include <mutex>

extern "C" {
#include <gst/gst.h>
#include <gst/base/gstpushsrc.h>
}

// Forward declaration (will be included after factory definitions)
namespace msf {
class BinSrcImpl;

// Creator function type for creating format readers
using ReaderCreatorFunc = std::function<std::unique_ptr<IFormatReader>()>;

// GStreamer element info structure
struct GstBinSrcInfo {
    std::string element_name;
    std::string long_name;
    std::string classification;
    std::string description;
    std::string author;
    GType (*get_type_func)(void);
    
    GstBinSrcInfo() : get_type_func(nullptr) {}
    GstBinSrcInfo(const std::string& name, const std::string& long_name, 
                  const std::string& classification, const std::string& description, 
                  const std::string& author, GType (*type_func)(void))
        : element_name(name), long_name(long_name), classification(classification),
          description(description), author(author), get_type_func(type_func) {}
};

/**
 * @brief Format Factory - Singleton pattern
 * 
 * Manages registration and creation of format readers.
 * Similar to AlgorithmFactory but for format readers.
 */
class FormatFactory {
public:
    // Get singleton instance
    static FormatFactory& GetInstance();
    
    /**
     * @brief Register a format type with its creator function
     * @param name Format type name (e.g., "cdg00")
     * @param creator Creator function that returns unique_ptr<IFormatReader>
     */
    void RegisterType(const std::string& name, ReaderCreatorFunc creator);
    
    /**
     * @brief Register a format type with GStreamer element info
     * @param name Format type name
     * @param creator Creator function
     * @param element_info GStreamer element information
     */
    void RegisterTypeWithElement(const std::string& name, 
                                 ReaderCreatorFunc creator,
                                 const GstBinSrcInfo& element_info);
    
    /**
     * @brief Create a reader instance by type name
     * @param type_name Format type name
     * @return Unique pointer to created reader, or nullptr if type not found
     */
    std::unique_ptr<IFormatReader> CreateReader(const std::string& type_name);
    
    /**
     * @brief Check if a type is registered
     * @param type_name Format type name
     * @return true if type is registered
     */
    bool IsRegistered(const std::string& type_name) const;
    
    /**
     * @brief Get list of registered types
     * @return Vector of registered type names
     */
    std::vector<std::string> GetRegisteredTypes() const;
    
    /**
     * @brief Get all registered GStreamer element infos
     * @return Vector of element info structures
     */
    std::vector<GstBinSrcInfo> GetGstElementInfos() const;
    
    /**
     * @brief Get GStreamer element info by format type name
     * @param type_name Format type name
     * @return Element info structure
     */
    GstBinSrcInfo GetGstElementInfo(const std::string& type_name) const;
    
    /**
     * @brief Register all GStreamer elements to plugin
     * @param plugin GstPlugin instance
     * @return true if all elements registered successfully
     */
    bool RegisterAllGstElements(GstPlugin* plugin);
    
    /**
     * @brief Clear all registered types (mainly for testing)
     */
    void ClearRegistrations();
    
    /**
     * @brief Get registration count
     * @return Number of registered types
     */
    size_t GetRegistrationCount() const;

private:
    // Private constructor for singleton
    FormatFactory() = default;
    
    // Non-copyable
    FormatFactory(const FormatFactory&) = delete;
    FormatFactory& operator=(const FormatFactory&) = delete;
    
    // Non-movable
    FormatFactory(FormatFactory&&) = delete;
    FormatFactory& operator=(FormatFactory&&) = delete;
    
    // Thread-safe access to registry
    mutable std::mutex registry_mutex_;
    std::map<std::string, ReaderCreatorFunc> registered_types_;
    std::map<std::string, GstBinSrcInfo> gst_element_infos_;
};

/**
 * @brief Auto-registration helper class
 * 
 * Create a static instance of this class to automatically register
 * a format reader type with the factory.
 */
template<typename ReaderType>
class FormatRegistrar {
public:
    explicit FormatRegistrar(const std::string& type_name) {
        FormatFactory::GetInstance().RegisterType(
            type_name,
            []() -> std::unique_ptr<IFormatReader> {
                return std::make_unique<ReaderType>();
            }
        );
    }
};

/**
 * @brief GStreamer format registrar with element info
 */
template<typename ReaderType>
class GstFormatRegistrar {
public:
    GstFormatRegistrar(const std::string& type_name, const std::string& element_name,
                      const std::string& long_name, const std::string& classification,
                      const std::string& description, const std::string& author,
                      GType (*get_type_func)(void)) {
        GstBinSrcInfo info(element_name, long_name, classification, description, author, get_type_func);
        
        FormatFactory::GetInstance().RegisterTypeWithElement(
            type_name,
            []() -> std::unique_ptr<IFormatReader> {
                return std::make_unique<ReaderType>();
            },
            info
        );
    }
};

} // namespace msf

// Helper function to get BinSrcImpl from element private data
// Forward declaration - implementation in each element type
extern "C" {
msf::BinSrcImpl* GetBinSrcImplFromElement(void* element);
}

// Helper template to get reader from element - forward declaration
namespace msf {
template<typename ReaderType>
ReaderType* GetReaderFromBinSrcElement(void* element);
} // namespace msf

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
            if (G_VALUE_HOLDS_UINT(gvalue)) {
                return msf::PropertyValue(static_cast<int>(g_value_get_uint(gvalue)));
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

/**
 * @brief Complete macro to define GStreamer format element with properties
 * 
 * This macro generates a complete GStreamer element for a format reader,
 * including automatic property bridging and lifecycle management.
 * 
 * Parameters:
 * - ReaderClass: The C++ reader class (e.g., msf::CDG00Reader)
 * - TypeName: Format type string (e.g., "cdg00")
 * - ElementClassName: GStreamer element class name (e.g., CDG00Src)
 * - element_name: Element name in lowercase (e.g., cdg00src)
 * - ELEMENT_NAME: Element name in uppercase (e.g., CDG00_SRC)
 * - LongName: Human-readable name (e.g., "CDG0.0 Source")
 * - Classification: GStreamer classification (e.g., "Source/Video/File")
 * - Description: Element description
 * - Author: Author information
 */
#define DEFINE_GST_FORMAT_ELEMENT_WITH_PROPERTIES(ReaderClass, TypeName, ElementClassName, element_name, ELEMENT_NAME, LongName, Classification, Description, Author) \
    \
    /* Property IDs */ \
    enum { \
        PROP_0_##ELEMENT_NAME = 0, \
        PROP_LOCATION_##ELEMENT_NAME, \
        PROP_DYNAMIC_BASE_##ELEMENT_NAME = 1000 \
    }; \
    \
    /* GStreamer element type declaration */ \
    G_BEGIN_DECLS \
    \
    struct _##ElementClassName { \
        GstPushSrc parent; \
    }; \
    \
    GType element_name##_get_type(void); \
    G_DECLARE_FINAL_TYPE(ElementClassName, element_name, MSF, ELEMENT_NAME, GstPushSrc) \
    \
    G_END_DECLS \
    \
    /* Private data structure */ \
    typedef struct { \
        msf::BinSrcImpl* impl; \
    } ElementClassName##Private; \
    \
    /* Forward declarations */ \
    static void element_name##_set_property(GObject* object, guint prop_id, const GValue* value, GParamSpec* pspec); \
    static void element_name##_get_property(GObject* object, guint prop_id, GValue* value, GParamSpec* pspec); \
    static void element_name##_finalize(GObject* object); \
    static gboolean element_name##_start(GstBaseSrc* src); \
    static gboolean element_name##_stop(GstBaseSrc* src); \
    static GstFlowReturn element_name##_create(GstPushSrc* src, GstBuffer** buf); \
    static GstCaps* element_name##_get_caps(GstBaseSrc* src, GstCaps* filter); \
    static gboolean element_name##_set_caps(GstBaseSrc* src, GstCaps* caps); \
    \
    /* Debug category */ \
    GST_DEBUG_CATEGORY_STATIC(element_name##_debug); \
    \
    /* GType definition with private data */ \
    G_DEFINE_TYPE_WITH_CODE(ElementClassName, element_name, GST_TYPE_PUSH_SRC, \
        G_ADD_PRIVATE(ElementClassName) \
        GST_DEBUG_CATEGORY_INIT(element_name##_debug, TypeName, 0, Description)); \
    \
    /* Class initialization */ \
    static void element_name##_class_init(ElementClassName##Class* klass) { \
        GObjectClass* gobject_class = G_OBJECT_CLASS(klass); \
        GstElementClass* element_class = GST_ELEMENT_CLASS(klass); \
        GstBaseSrcClass* basesrc_class = GST_BASE_SRC_CLASS(klass); \
        GstPushSrcClass* pushsrc_class = GST_PUSH_SRC_CLASS(klass); \
        \
        gobject_class->set_property = element_name##_set_property; \
        gobject_class->get_property = element_name##_get_property; \
        gobject_class->finalize = element_name##_finalize; \
        \
        /* Install location property */ \
        g_object_class_install_property(gobject_class, PROP_LOCATION_##ELEMENT_NAME, \
            g_param_spec_string("location", "Location", \
                              "Location of the file to read", \
                              "", (GParamFlags)(G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS))); \
        \
        /* Auto-install reader-specific properties */ \
        guint prop_id = PROP_DYNAMIC_BASE_##ELEMENT_NAME; \
        try { \
            /* Create a temporary reader to get property definitions */ \
            auto temp_reader = std::make_unique<ReaderClass>(); \
            msf::PropertyDefinitions definitions = temp_reader->GetPropertyDefinitions(); \
            GST_INFO("Auto-registering %zu properties for %s", definitions.size(), TypeName); \
            for (const auto& def : definitions) { \
                try { \
                    GParamSpec* pspec = CreateGParamSpecFromDefinition(def); \
                    if (pspec) { \
                        g_object_class_install_property(gobject_class, prop_id++, pspec); \
                        GST_DEBUG("  ✅ Registered property: %s (%s)", def.name.c_str(), \
                                 def.description.c_str()); \
                    } else { \
                        GST_WARNING("  ⚠️  Failed to create GParamSpec for property: %s", def.name.c_str()); \
                    } \
                } catch (const std::exception& e) { \
                    GST_ERROR("  ❌ Exception creating property '%s': %s", def.name.c_str(), e.what()); \
                } \
            } \
            GST_INFO("Successfully auto-registered %d properties for %s", \
                     prop_id - PROP_DYNAMIC_BASE_##ELEMENT_NAME, TypeName); \
        } catch (const std::exception& e) { \
            GST_ERROR("Failed to auto-register properties for %s: %s", TypeName, e.what()); \
        } \
        \
        gst_element_class_set_static_metadata(element_class, \
            LongName, Classification, Description, Author); \
        \
        /* Add pad template */ \
        GstStaticPadTemplate src_template = GST_STATIC_PAD_TEMPLATE("src", \
            GST_PAD_SRC, GST_PAD_ALWAYS, \
            GST_STATIC_CAPS("video/x-raw, " \
                          "format=(string)GRAY8, " \
                          "width=(int)[1,2147483647], " \
                          "height=(int)[1,2147483647], " \
                          "framerate=(fraction)[0/1,2147483647/1]")); \
        gst_element_class_add_static_pad_template(element_class, &src_template); \
        \
        basesrc_class->start = GST_DEBUG_FUNCPTR(element_name##_start); \
        basesrc_class->stop = GST_DEBUG_FUNCPTR(element_name##_stop); \
        basesrc_class->get_caps = GST_DEBUG_FUNCPTR(element_name##_get_caps); \
        basesrc_class->set_caps = GST_DEBUG_FUNCPTR(element_name##_set_caps); \
        pushsrc_class->create = GST_DEBUG_FUNCPTR(element_name##_create); \
    } \
    \
    /* Instance initialization */ \
    static void element_name##_init(ElementClassName* element) { \
        ElementClassName##Private* priv = (ElementClassName##Private*)element_name##_get_instance_private(element); \
        \
        /* Create reader instance */ \
        auto reader = msf::FormatFactory::GetInstance().CreateReader(TypeName); \
        if (!reader) { \
            GST_ERROR_OBJECT(element, "Failed to create reader for format: %s", TypeName); \
            priv->impl = nullptr; \
            return; \
        } \
        \
        /* Create BinSrcImpl with the reader */ \
        try { \
            priv->impl = new msf::BinSrcImpl(std::move(reader)); \
        } catch (const std::exception& e) { \
            GST_ERROR_OBJECT(element, "Failed to create BinSrcImpl: %s", e.what()); \
            priv->impl = nullptr; \
        } \
    } \
    \
    /* Finalize */ \
    static void element_name##_finalize(GObject* object) { \
        ElementClassName* element = MSF_##ELEMENT_NAME(object); \
        ElementClassName##Private* priv = (ElementClassName##Private*)element_name##_get_instance_private(element); \
        \
        if (priv->impl) { \
            delete priv->impl; \
            priv->impl = nullptr; \
        } \
        \
        G_OBJECT_CLASS(element_name##_parent_class)->finalize(object); \
    } \
    \
    /* Property setter */ \
    static void element_name##_set_property(GObject* object, guint prop_id, const GValue* value, GParamSpec* pspec) { \
        ElementClassName* element = MSF_##ELEMENT_NAME(object); \
        ElementClassName##Private* priv = (ElementClassName##Private*)element_name##_get_instance_private(element); \
        \
        if (!priv->impl) { \
            GST_ERROR_OBJECT(element, "No implementation instance"); \
            return; \
        } \
        \
        switch (prop_id) { \
            case PROP_LOCATION_##ELEMENT_NAME: { \
                const gchar* location = g_value_get_string(value); \
                if (location) { \
                    priv->impl->SetLocation(std::string(location)); \
                } \
                break; \
            } \
            default: \
                if (prop_id >= PROP_DYNAMIC_BASE_##ELEMENT_NAME) { \
                    /* Bridge to reader properties */ \
                    if (priv->impl) { \
                        auto* reader_ptr = priv->impl->GetReader(); \
                        auto* reader = dynamic_cast<ReaderClass*>(reader_ptr); \
                        if (reader) { \
                            const gchar* prop_name = g_param_spec_get_name(pspec); \
                            if (prop_name) { \
                                msf::PropertyType prop_type = msf::PROPERTY_TYPE_STRING; \
                                switch (G_VALUE_TYPE(value)) { \
                                    case G_TYPE_STRING: prop_type = msf::PROPERTY_TYPE_STRING; break; \
                                    case G_TYPE_INT: prop_type = msf::PROPERTY_TYPE_INTEGER; break; \
                                    case G_TYPE_UINT: prop_type = msf::PROPERTY_TYPE_INTEGER; break; \
                                    case G_TYPE_FLOAT: prop_type = msf::PROPERTY_TYPE_FLOAT; break; \
                                    case G_TYPE_BOOLEAN: prop_type = msf::PROPERTY_TYPE_BOOLEAN; break; \
                                } \
                                msf::PropertyValue prop_value = ConvertGValueToPropertyValue(value, prop_type); \
                                reader->SetProperty(std::string(prop_name), prop_value); \
                            } \
                        } \
                    } \
                } else { \
                    G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec); \
                } \
                break; \
        } \
    } \
    \
    /* Property getter */ \
    static void element_name##_get_property(GObject* object, guint prop_id, GValue* value, GParamSpec* pspec) { \
        ElementClassName* element = MSF_##ELEMENT_NAME(object); \
        ElementClassName##Private* priv = (ElementClassName##Private*)element_name##_get_instance_private(element); \
        \
        if (!priv->impl) { \
            GST_ERROR_OBJECT(element, "No implementation instance"); \
            return; \
        } \
        \
        switch (prop_id) { \
            case PROP_LOCATION_##ELEMENT_NAME: \
                g_value_set_string(value, priv->impl->GetLocation().c_str()); \
                break; \
            default: \
                if (prop_id >= PROP_DYNAMIC_BASE_##ELEMENT_NAME) { \
                    /* Bridge to reader properties */ \
                    if (priv->impl) { \
                        auto* reader_ptr = priv->impl->GetReader(); \
                        auto* reader = dynamic_cast<ReaderClass*>(reader_ptr); \
                        if (reader) { \
                            const gchar* prop_name = g_param_spec_get_name(pspec); \
                            if (prop_name) { \
                                msf::PropertyValue prop_value = reader->GetProperty(std::string(prop_name)); \
                                ConvertPropertyValueToGValue(prop_value, value); \
                            } \
                        } \
                    } \
                } else { \
                    G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec); \
                } \
                break; \
        } \
    } \
    \
    /* Start */ \
    static gboolean element_name##_start(GstBaseSrc* src) { \
        ElementClassName* element = MSF_##ELEMENT_NAME(src); \
        ElementClassName##Private* priv = (ElementClassName##Private*)element_name##_get_instance_private(element); \
        \
        if (!priv->impl) { \
            GST_ERROR_OBJECT(element, "No implementation instance"); \
            return FALSE; \
        } \
        \
        if (!priv->impl->Start()) { \
            GST_ERROR_OBJECT(element, "Failed to start"); \
            return FALSE; \
        } \
        \
        GST_INFO_OBJECT(element, "Started %s", TypeName); \
        return TRUE; \
    } \
    \
    /* Stop */ \
    static gboolean element_name##_stop(GstBaseSrc* src) { \
        ElementClassName* element = MSF_##ELEMENT_NAME(src); \
        ElementClassName##Private* priv = (ElementClassName##Private*)element_name##_get_instance_private(element); \
        \
        if (!priv->impl) { \
            return TRUE; \
        } \
        \
        priv->impl->Stop(); \
        GST_INFO_OBJECT(element, "Stopped %s", TypeName); \
        return TRUE; \
    } \
    \
    /* Create buffer */ \
    static GstFlowReturn element_name##_create(GstPushSrc* src, GstBuffer** buf) { \
        ElementClassName* element = MSF_##ELEMENT_NAME(src); \
        ElementClassName##Private* priv = (ElementClassName##Private*)element_name##_get_instance_private(element); \
        \
        if (!priv->impl) { \
            GST_ERROR_OBJECT(element, "No implementation instance"); \
            return GST_FLOW_ERROR; \
        } \
        \
        return priv->impl->Create(buf); \
    } \
    \
    /* Get caps */ \
    static GstCaps* element_name##_get_caps(GstBaseSrc* src, GstCaps* filter) { \
        ElementClassName* element = MSF_##ELEMENT_NAME(src); \
        ElementClassName##Private* priv = (ElementClassName##Private*)element_name##_get_instance_private(element); \
        \
        if (!priv->impl) { \
            GST_ERROR_OBJECT(element, "No implementation instance"); \
            return nullptr; \
        } \
        \
        GstCaps* caps = priv->impl->GetCaps(); \
        if (filter) { \
            GstCaps* intersection = gst_caps_intersect_full(filter, caps, GST_CAPS_INTERSECT_FIRST); \
            gst_caps_unref(caps); \
            caps = intersection; \
        } \
        \
        return caps; \
    } \
    \
    /* Set caps */ \
    static gboolean element_name##_set_caps(GstBaseSrc* src, GstCaps* caps) { \
        ElementClassName* element = MSF_##ELEMENT_NAME(src); \
        ElementClassName##Private* priv = (ElementClassName##Private*)element_name##_get_instance_private(element); \
        \
        if (!priv->impl) { \
            GST_ERROR_OBJECT(element, "No implementation instance"); \
            return FALSE; \
        } \
        \
        return priv->impl->SetCaps(caps) ? TRUE : FALSE; \
    } \
    \
    /* Helper function to get impl from element */ \
    extern "C" msf::BinSrcImpl* GetBinSrcImplFromElement_##element_name(void* element) { \
        if (!element) return nullptr; \
        ElementClassName* elem = MSF_##ELEMENT_NAME(element); \
        ElementClassName##Private* priv = (ElementClassName##Private*)element_name##_get_instance_private(elem); \
        return priv->impl; \
    } \
    \
    /* Override GetBinSrcImplFromElement for this element type */ \
    extern "C" msf::BinSrcImpl* GetBinSrcImplFromElement(void* element) { \
        return GetBinSrcImplFromElement_##element_name(element); \
    } \
    \
    /* Auto-registration to factory */ \
    namespace { \
        static msf::GstFormatRegistrar<ReaderClass> \
            gst_format_registrar_##element_name(TypeName, #element_name, LongName, Classification, Description, Author, element_name##_get_type); \
    }

#endif /* MSF_FORMAT_FACTORY_HPP */
