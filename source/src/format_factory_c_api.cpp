/**
 * @file format_factory_c_api.cpp
 * @brief C API wrapper for Format Factory
 * @copyright Copyright (C) 2025 MSF Project
 */

#include <memory>

extern "C" {
#include "bin_file_src.h"
}

#include "format_factory.hpp"
#include "format_reader.hpp"

extern "C" {

// Internal wrapper structure to hold C++ objects
struct FormatFactoryWrapper {
    std::unique_ptr<msf::FormatReader> reader;
    
    FormatFactoryWrapper(std::unique_ptr<msf::FormatReader> r) 
        : reader(std::move(r)) {}
};

FormatFactoryHandle format_factory_create(RsRawFormat format) {
    try {
        GST_DEBUG("Creating format factory for format %d", format);
        auto reader = msf::FormatFactory::CreateReader(format);
        if (!reader) {
            GST_ERROR("Failed to create format reader for format %d", format);
            return nullptr;
        }
        
        GST_DEBUG("Format reader created and initialized successfully");
        auto wrapper = std::make_unique<FormatFactoryWrapper>(std::move(reader));
        return reinterpret_cast<FormatFactoryHandle>(wrapper.release());
    } 
    catch (const std::exception& e) {
        GST_ERROR("Exception in format_factory_create: %s", e.what());
        return nullptr;
    }
    catch (...) {
        GST_ERROR("Unknown exception in format_factory_create");
        return nullptr;
    }
}

void format_factory_destroy(FormatFactoryHandle handle) {
    if (!handle) {
        return;
    }
    
    try {
        auto* wrapper = reinterpret_cast<FormatFactoryWrapper*>(handle);
        if (wrapper && wrapper->reader) {
            wrapper->reader->Close();
        }
        delete wrapper;
    }
    catch (const std::exception& e) {
        GST_ERROR("Exception in format_factory_destroy: %s", e.what());
    }
    catch (...) {
        GST_ERROR("Unknown exception in format_factory_destroy");
    }
}

void set_binfilesrc_property(FormatFactoryHandle handle, BinFileSrc* src) {
    if (!handle || !src) {
        GST_WARNING("Invalid handle or src in set_binfilesrc_property");
        return;
    }
    
    try {
        auto* wrapper = reinterpret_cast<FormatFactoryWrapper*>(handle);
        if (!wrapper || !wrapper->reader) {
            GST_WARNING("Invalid wrapper or reader in set_binfilesrc_property");
            return;
        }
        
        wrapper->reader->SetBinFileSrcProperty(src);
    }
    catch (const std::exception& e) {
        GST_ERROR("Exception in set_binfilesrc_property: %s", e.what());
    }
    catch (...) {
        GST_ERROR("Unknown exception in set_binfilesrc_property");
    }
}

GstBuffer* format_factory_process_data(FormatFactoryHandle handle,
                                       const guint8*       data,
                                       gsize               size,
                                       GstCaps*            caps) {
    if (!handle || !data || size == 0) {
        GST_WARNING("Invalid parameters in format_factory_process_data");
        return nullptr;
    }
    
    try {
        auto* wrapper = reinterpret_cast<FormatFactoryWrapper*>(handle);
        if (!wrapper || !wrapper->reader) {
            GST_WARNING("Invalid wrapper or reader in format_factory_process_data");
            return nullptr;
        }
        
        return wrapper->reader->ProcessFrame(data, size, caps);
    }
    catch (const std::exception& e) {
        GST_ERROR("Exception in format_factory_process_data: %s", e.what());
        return nullptr;
    }
    catch (...) {
        GST_ERROR("Unknown exception in format_factory_process_data");
        return nullptr;
    }
}

}  // extern "C"
