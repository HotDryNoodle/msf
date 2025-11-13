/* MSF Algorithm Factory Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "algorithm_factory.hpp"
#include <gst/gst.h>
#include <algorithm>

namespace msf {

AlgorithmFactory& AlgorithmFactory::GetInstance() {
    static AlgorithmFactory instance;
    return instance;
}

void AlgorithmFactory::RegisterType(const std::string& name, CreatorFunc creator) {
    if (name.empty() || !creator) {
        GST_ERROR("Invalid registration: name='%s', creator=%s", 
                  name.c_str(), creator ? "valid" : "null");
        return;
    }
    
    std::lock_guard<std::mutex> lock(registry_mutex_);
    
    if (registered_types_.find(name) != registered_types_.end()) {
        GST_WARNING("Algorithm type '%s' is already registered, overwriting", name.c_str());
    }
    
    registered_types_[name] = creator;
    
    GST_INFO("Registered algorithm type: '%s' (total types: %zu)", 
             name.c_str(), registered_types_.size());
}

void AlgorithmFactory::RegisterTypeWithElement(const std::string& name, CreatorFunc creator, 
                                               const GstElementInfo& element_info) {
    if (name.empty() || !creator) {
        GST_ERROR("Invalid registration: name='%s', creator=%s", 
                  name.c_str(), creator ? "valid" : "null");
        return;
    }
    
    std::lock_guard<std::mutex> lock(registry_mutex_);
    
    if (registered_types_.find(name) != registered_types_.end()) {
        GST_WARNING("Algorithm type '%s' is already registered, overwriting", name.c_str());
    }
    
    registered_types_[name] = creator;
    gst_element_infos_[name] = element_info;
    
    GST_INFO("Registered algorithm type with GStreamer element: '%s' -> '%s' (total types: %zu)", 
             name.c_str(), element_info.element_name.c_str(), registered_types_.size());
}

std::unique_ptr<IAlgorithmProcessor> AlgorithmFactory::CreateProcessor(const std::string& type_name) {
    if (type_name.empty()) {
        GST_ERROR("Empty type name provided for processor creation");
        return nullptr;
    }
    
    std::lock_guard<std::mutex> lock(registry_mutex_);
    
    auto it = registered_types_.find(type_name);
    if (it == registered_types_.end()) {
        GST_ERROR("Unknown algorithm type: '%s'", type_name.c_str());
        return nullptr;
    }
    
    try {
        auto processor = it->second();
        if (!processor) {
            GST_ERROR("Creator function for type '%s' returned null", type_name.c_str());
            return nullptr;
        }
        
        GST_DEBUG("Created processor instance for type: '%s'", type_name.c_str());
        return processor;
    } catch (const std::exception& e) {
        GST_ERROR("Exception while creating processor for type '%s': %s", 
                  type_name.c_str(), e.what());
        return nullptr;
    } catch (...) {
        GST_ERROR("Unknown exception while creating processor for type '%s'", type_name.c_str());
        return nullptr;
    }
}

bool AlgorithmFactory::IsRegistered(const std::string& type_name) const {
    std::lock_guard<std::mutex> lock(registry_mutex_);
    return registered_types_.find(type_name) != registered_types_.end();
}

std::vector<std::string> AlgorithmFactory::GetRegisteredTypes() const {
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

std::vector<GstElementInfo> AlgorithmFactory::GetGstElementInfos() const {
    std::lock_guard<std::mutex> lock(registry_mutex_);
    
    std::vector<GstElementInfo> infos;
    infos.reserve(gst_element_infos_.size());
    
    for (const auto& pair : gst_element_infos_) {
        infos.emplace_back(pair.second);
    }
    
    return infos;
}

GstElementInfo AlgorithmFactory::GetGstElementInfo(const std::string& type_name) const {
    std::lock_guard<std::mutex> lock(registry_mutex_);
    
    auto it = gst_element_infos_.find(type_name);
    if (it != gst_element_infos_.end()) {
        return it->second;
    }
    
    return GstElementInfo(); // 返回空的信息
}

bool AlgorithmFactory::RegisterAllGstElements(GstPlugin* plugin) {
    if (!plugin) {
        GST_ERROR("Invalid plugin pointer");
        return false;
    }
    
    std::lock_guard<std::mutex> lock(registry_mutex_);
    
    bool all_success = true;
    size_t registered_count = 0;
    
    for (const auto& pair : gst_element_infos_) {
        const auto& info = pair.second;
        
        if (!info.get_type_func) {
            GST_WARNING("No get_type_func for element '%s', skipping", info.element_name.c_str());
            continue;
        }
        
        GType element_type = info.get_type_func();
        if (element_type == G_TYPE_INVALID) {
            GST_ERROR("Invalid GType returned for element '%s'", info.element_name.c_str());
            all_success = false;
            continue;
        }
        
        if (!gst_element_register(plugin, info.element_name.c_str(), GST_RANK_NONE, element_type)) {
            GST_ERROR("Failed to register GStreamer element: '%s'", info.element_name.c_str());
            all_success = false;
            continue;
        }
        
        GST_INFO("Successfully registered GStreamer element: '%s' (type: %s)", 
                 info.element_name.c_str(), g_type_name(element_type));
        registered_count++;
    }
    
    GST_INFO("Registered %zu/%zu GStreamer elements from algorithm factory", 
             registered_count, gst_element_infos_.size());
    
    return all_success;
}

void AlgorithmFactory::ClearRegistrations() {
    std::lock_guard<std::mutex> lock(registry_mutex_);
    
    size_t algorithm_count = registered_types_.size();
    size_t element_count = gst_element_infos_.size();
    
    registered_types_.clear();
    gst_element_infos_.clear();
    
    GST_INFO("Cleared %zu algorithm type registrations and %zu GStreamer element registrations", 
             algorithm_count, element_count);
}

size_t AlgorithmFactory::GetRegistrationCount() const {
    std::lock_guard<std::mutex> lock(registry_mutex_);
    return registered_types_.size();
}

} // namespace msf

