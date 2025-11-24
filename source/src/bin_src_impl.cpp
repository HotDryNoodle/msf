/**
 * @file bin_src_impl.cpp
 * @brief BinSrc Implementation
 * @copyright Copyright (C) 2025 MSF Project
 */

#include "bin_src_impl.hpp"
#include <cstring>
#include <cerrno>
#include <stdexcept>

// extern "C" {
#include <gst/gst.h>
#include <gst/video/video.h>
// }

namespace msf {

BinSrcImpl::BinSrcImpl(std::unique_ptr<IFormatReader> reader)
    : reader_(std::move(reader)),
      file_(nullptr),
      file_size_(0),
      current_offset_(0),
      is_eos_(false),
      cached_caps_(nullptr),
      frame_number_(0) {
    if (!reader_) {
        throw std::runtime_error("BinSrcImpl: Reader cannot be null");
    }
}

BinSrcImpl::~BinSrcImpl() {
    Stop();
    if (cached_caps_) {
        gst_caps_unref(cached_caps_);
        cached_caps_ = nullptr;
    }
}

bool BinSrcImpl::SetLocation(const std::string& location) {
    if (file_) {
        GST_WARNING("Cannot change location while file is open");
        return false;
    }
    
    location_ = location;
    GST_DEBUG("Location set to: %s", location_.c_str());
    return true;
}

bool BinSrcImpl::Start() {
    if (!reader_) {
        GST_ERROR("No reader available");
        return false;
    }
    
    if (location_.empty()) {
        GST_ERROR("No location specified");
        return false;
    }
    
    // Open file
    if (!OpenFile()) {
        return false;
    }
    
    // Read header if format has one
    if (reader_->HasHeader()) {
        if (!reader_->ReadHeader()) {
            GST_ERROR("Failed to read format header");
            CloseFile();
            return false;
        }
        
        // Skip header in file
        gsize header_size = reader_->GetHeaderSize();
        if (fseek(file_, header_size, SEEK_SET) != 0) {
            GST_ERROR("Failed to skip header: %s", strerror(errno));
            CloseFile();
            return false;
        }
        file_size_ -= header_size;
    }
    
    // Reset state
    current_offset_ = 0;
    is_eos_ = false;
    frame_number_ = 0;
    
    GST_INFO("BinSrc started successfully");
    return true;
}

bool BinSrcImpl::Stop() {
    CloseFile();
    
    if (reader_) {
        reader_->Close();
    }
    
    current_offset_ = 0;
    is_eos_ = false;
    frame_number_ = 0;
    
    GST_INFO("BinSrc stopped");
    return true;
}

GstFlowReturn BinSrcImpl::Create(GstBuffer** buffer) {
    if (!reader_) {
        GST_ERROR("No reader available");
        return GST_FLOW_ERROR;
    }
    
    if (is_eos_) {
        GST_INFO("End of stream reached");
        return GST_FLOW_EOS;
    }
    
    if (!file_) {
        GST_ERROR("File not open");
        return GST_FLOW_ERROR;
    }
    
    // Get block size from reader
    gsize block_size = reader_->GetBlockSize();
    gint64 stride_offset = reader_->GetStrideOffset();
    
    // Calculate seek position
    gint64 seek_position = current_offset_;
    if (reader_->HasHeader()) {
        seek_position += reader_->GetHeaderSize();
    }
    
    // Seek to position
    if (fseek(file_, seek_position, SEEK_SET) != 0) {
        GST_ERROR("Failed to seek to position %lld: %s", 
                  (long long)seek_position, strerror(errno));
        return GST_FLOW_ERROR;
    }
    
    // Allocate temporary buffer for reading
    std::vector<guint8> temp_data(block_size);
    gsize bytes_read = fread(temp_data.data(), 1, block_size, file_);
    
    if (bytes_read == 0) {
        if (feof(file_)) {
            GST_INFO("Reached end of file");
            is_eos_ = true;
            return GST_FLOW_EOS;
        } else {
            GST_ERROR("Failed to read data: %s", strerror(errno));
            return GST_FLOW_ERROR;
        }
    }
    
    // Process data through reader
    GstCaps* caps = GetCaps();
    *buffer = reader_->ProcessFrame(temp_data.data(), bytes_read, caps);
    gst_caps_unref(caps);
    
    if (!*buffer) {
        GST_ERROR("Reader failed to process frame");
        return GST_FLOW_ERROR;
    }
    
    // Set buffer metadata
    GST_BUFFER_OFFSET(*buffer) = frame_number_;
    GST_BUFFER_OFFSET_END(*buffer) = frame_number_ + 1;
    
    // Update state
    current_offset_ += stride_offset;
    frame_number_++;
    
    GST_DEBUG("Created buffer for frame %llu, size %zu bytes", 
              (unsigned long long)frame_number_ - 1, bytes_read);
    
    return GST_FLOW_OK;
}

GstCaps* BinSrcImpl::GetCaps() {
    if (cached_caps_) {
        return gst_caps_ref(cached_caps_);
    }
    
    if (!reader_) {
        GST_ERROR("No reader available");
        return nullptr;
    }
    
    // Let the reader generate caps based on its current configuration
    cached_caps_ = reader_->GetCaps();
    
    if (!cached_caps_) {
        GST_ERROR("Reader failed to generate caps");
        return nullptr;
    }
    
    GST_INFO("BinSrcImpl using reader-generated caps: %" GST_PTR_FORMAT, cached_caps_);
    
    return gst_caps_ref(cached_caps_);
}

bool BinSrcImpl::SetCaps(GstCaps* caps) {
    if (cached_caps_) {
        gst_caps_unref(cached_caps_);
    }
    cached_caps_ = gst_caps_ref(caps);
    
    GST_INFO("Caps set to: %" GST_PTR_FORMAT, cached_caps_);
    return true;
}

bool BinSrcImpl::OpenFile() {
    if (file_) {
        GST_WARNING("File already open");
        return true;
    }
    
    file_ = fopen(location_.c_str(), "rb");
    if (!file_) {
        GST_ERROR("Could not open file '%s': %s", 
                  location_.c_str(), strerror(errno));
        return false;
    }
    
    // Get file size
    fseek(file_, 0, SEEK_END);
    file_size_ = ftell(file_);
    fseek(file_, 0, SEEK_SET);
    
    GST_INFO("Opened file '%s', size: %zu bytes", 
             location_.c_str(), file_size_);
    
    return true;
}

void BinSrcImpl::CloseFile() {
    if (file_) {
        fclose(file_);
        file_ = nullptr;
        file_size_ = 0;
    }
}

gsize BinSrcImpl::ReadData(guint8* buffer, gsize size) {
    if (!file_) {
        return 0;
    }
    
    return fread(buffer, 1, size, file_);
}

} // namespace msf


