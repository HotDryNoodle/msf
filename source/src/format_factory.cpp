/**
 * @file format_factory.cpp
 * @brief Format Factory Implementation
 * @copyright Copyright (C) 2025 MSF Project
 */

#include "format_factory.hpp"
#include <gst/gst.h>
#include <algorithm>

namespace msf {

FormatFactory& FormatFactory::GetInstance() {
    static FormatFactory instance;
    return instance;
}

void FormatFactory::RegisterType(const std::string& name, ReaderCreatorFunc creator) {
    if (name.empty() || !creator) {
        GST_ERROR("Invalid registration: name='%s', creator=%s", 
                  name.c_str(), creator ? "valid" : "null");
        return;
    }
    
    std::lock_guard<std::mutex> lock(registry_mutex_);
    
    if (registered_types_.find(name) != registered_types_.end()) {
        GST_WARNING("Format type '%s' is already registered, overwriting", name.c_str());
    }
    
    registered_types_[name] = creator;
    
    GST_INFO("Registered format type: '%s' (total types: %zu)", 
             name.c_str(), registered_types_.size());
}

void FormatFactory::RegisterTypeWithElement(const std::string& name, 
                                            ReaderCreatorFunc creator,
                                            const GstBinSrcInfo& element_info) {
    if (name.empty() || !creator) {
        GST_ERROR("Invalid registration: name='%s', creator=%s", 
                  name.c_str(), creator ? "valid" : "null");
        return;
    }
    
    std::lock_guard<std::mutex> lock(registry_mutex_);
    
    if (registered_types_.find(name) != registered_types_.end()) {
        GST_WARNING("Format type '%s' is already registered, overwriting", name.c_str());
    }
    
    registered_types_[name] = creator;
    gst_element_infos_[name] = element_info;
    
    GST_INFO("Registered format type with element: '%s' -> '%s' (total: %zu)", 
             name.c_str(), element_info.element_name.c_str(), registered_types_.size());
}

std::unique_ptr<IFormatReader> FormatFactory::CreateReader(const std::string& type_name) {
    if (type_name.empty()) {
        GST_ERROR("Empty type name provided for reader creation");
        return nullptr;
    }
    
    std::lock_guard<std::mutex> lock(registry_mutex_);
    
    auto it = registered_types_.find(type_name);
    if (it == registered_types_.end()) {
        GST_ERROR("Unknown format type: '%s'", type_name.c_str());
        return nullptr;
    }
    
    try {
        auto reader = it->second();
        if (!reader) {
            GST_ERROR("Creator function for type '%s' returned null", type_name.c_str());
            return nullptr;
        }
        
        // Initialize the reader
        if (!reader->Initialize()) {
            GST_ERROR("Failed to initialize reader for type '%s'", type_name.c_str());
            return nullptr;
        }
        
        GST_DEBUG("Created reader instance for type: '%s'", type_name.c_str());
        return reader;
    } catch (const std::exception& e) {
        GST_ERROR("Exception while creating reader for type '%s': %s", 
                  type_name.c_str(), e.what());
        return nullptr;
    } catch (...) {
        GST_ERROR("Unknown exception while creating reader for type '%s'", type_name.c_str());
        return nullptr;
    }
}

bool FormatFactory::IsRegistered(const std::string& type_name) const {
    std::lock_guard<std::mutex> lock(registry_mutex_);
    return registered_types_.find(type_name) != registered_types_.end();
}

std::vector<std::string> FormatFactory::GetRegisteredTypes() const {
    std::lock_guard<std::mutex> lock(registry_mutex_);
    
    std::vector<std::string> types;
    types.reserve(registered_types_.size());
    
    for (const auto& pair : registered_types_) {
        types.emplace_back(pair.first);
    }
    
    // Sort for consistent ordering
    std::sort(types.begin(), types.end());
    
    return types;
}

std::vector<GstBinSrcInfo> FormatFactory::GetGstElementInfos() const {
    std::lock_guard<std::mutex> lock(registry_mutex_);
    
    std::vector<GstBinSrcInfo> infos;
    infos.reserve(gst_element_infos_.size());
    
    for (const auto& pair : gst_element_infos_) {
        infos.emplace_back(pair.second);
    }
    
    return infos;
}

GstBinSrcInfo FormatFactory::GetGstElementInfo(const std::string& type_name) const {
    std::lock_guard<std::mutex> lock(registry_mutex_);
    
    auto it = gst_element_infos_.find(type_name);
    if (it != gst_element_infos_.end()) {
        return it->second;
    }
    
    return GstBinSrcInfo();
}

bool FormatFactory::RegisterAllGstElements(GstPlugin* plugin) {
    if (!plugin) {
        GST_ERROR("Invalid plugin pointer");
        return false;
    }
    
    std::lock_guard<std::mutex> lock(registry_mutex_);
    
    bool all_success = true;
    for (const auto& pair : gst_element_infos_) {
        const std::string& type_name = pair.first;
        const GstBinSrcInfo& info = pair.second;
        
        if (!info.get_type_func) {
            GST_WARNING("No GType function for format type '%s', skipping", type_name.c_str());
            continue;
        }
        
        GType gtype = info.get_type_func();
        if (gtype == G_TYPE_INVALID) {
            GST_ERROR("Invalid GType for format type '%s'", type_name.c_str());
            all_success = false;
            continue;
        }
        
        if (!gst_element_register(plugin, info.element_name.c_str(), GST_RANK_NONE, gtype)) {
            GST_ERROR("Failed to register element '%s' for format type '%s'", 
                     info.element_name.c_str(), type_name.c_str());
            all_success = false;
        } else {
            GST_INFO("Registered GStreamer element: '%s' (%s)", 
                    info.element_name.c_str(), info.long_name.c_str());
        }
    }
    
    return all_success;
}

void FormatFactory::ClearRegistrations() {
    std::lock_guard<std::mutex> lock(registry_mutex_);
    
    size_t count = registered_types_.size();
    registered_types_.clear();
    gst_element_infos_.clear();
    
    GST_INFO("Cleared %zu format type registrations", count);
}

size_t FormatFactory::GetRegistrationCount() const {
    std::lock_guard<std::mutex> lock(registry_mutex_);
    return registered_types_.size();
}

} // namespace msf
