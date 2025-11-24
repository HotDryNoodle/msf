/**
 * @file bin_src_impl.hpp
 * @brief C++ Implementation class for Binary Source Elements
 * @copyright Copyright (C) 2025 MSF Project
 */

#ifndef MSF_BIN_SRC_IMPL_HPP
#define MSF_BIN_SRC_IMPL_HPP

#include "format_factory.hpp"
#include <memory>
#include <string>
#include <cstdio>
#include <gst/gst.h>
#include <gst/video/video.h>


namespace msf {

/**
 * @brief C++ implementation class for Binary Source Elements
 * 
 * This class handles the actual business logic for binary source elements.
 * Each element is bound to a specific format reader at construction time.
 */
class BinSrcImpl {
public:
    /**
     * @brief Construct BinSrcImpl with a specific reader
     * @param reader Format reader instance (must not be null)
     */
    explicit BinSrcImpl(std::unique_ptr<IFormatReader> reader);
    ~BinSrcImpl();
    
    // File management
    bool SetLocation(const std::string& location);
    const std::string& GetLocation() const { return location_; }
    
    // Lifecycle management
    bool Start();
    bool Stop();
    
    // Data processing
    GstFlowReturn Create(GstBuffer** buffer);
    
    // Caps management
    GstCaps* GetCaps();
    bool SetCaps(GstCaps* caps);
    
    // Reader access (for property bridging)
    IFormatReader* GetReader() { return reader_.get(); }
    const IFormatReader* GetReader() const { return reader_.get(); }
    
private:
    // Format reader (fixed at construction)
    std::unique_ptr<IFormatReader> reader_;
    
    // File handling
    std::string location_;
    FILE* file_;
    gsize file_size_;
    gint64 current_offset_;
    bool is_eos_;
    
    // Caps caching
    GstCaps* cached_caps_;
    
    // Frame counter
    guint64 frame_number_;
    
    // Helper methods
    bool OpenFile();
    void CloseFile();
    gsize ReadData(guint8* buffer, gsize size);
};

} // namespace msf

#endif // MSF_BIN_SRC_IMPL_HPP

