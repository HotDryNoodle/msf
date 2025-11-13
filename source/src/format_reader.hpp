/**
 * @file format_reader.hpp
 * @brief Abstract base class for format readers
 * @copyright Copyright (C) 2025 MSF Project
 */

#ifndef MSF_FORMAT_READER_HPP
#define MSF_FORMAT_READER_HPP

extern "C" {
#include <gst/gst.h>
#include <gst/video/video.h>
}

#include "bin_file_src.h"

namespace msf {

// Forward declaration
class FormatFactory;

/**
 * @brief Abstract base class for format readers
 * 
 * This class defines the interface for reading different
 * remote sensing data formats.
 */
class FormatReader {
    friend class FormatFactory;  // Allow factory to call Initialize()
    
public:
    FormatReader()          = default;
    virtual ~FormatReader() = default;

    // Non-copyable, movable
    FormatReader(const FormatReader&)            = delete;
    FormatReader& operator=(const FormatReader&) = delete;
    FormatReader(FormatReader&&)                 = default;
    FormatReader& operator=(FormatReader&&)      = default;

    /**
     * @brief Read and parse file header
     * @return true if header parsed successfully
     */
    virtual bool ReadHeader() = 0;

    /**
     * @brief Process frame data and create GstBuffer
     * @param data Raw data pointer
     * @param size Data size in bytes
     * @param caps GStreamer caps for the data
     * @return Processed GstBuffer or nullptr on error
     */
    virtual GstBuffer* ProcessFrame(const guint8* data,
                                    gsize         size,
                                    GstCaps*      caps) = 0;

    /**
     * @brief Set BinFileSrc properties based on format requirements
     * @param src BinFileSrc instance to configure
     */
    virtual void SetBinFileSrcProperty(BinFileSrc* src) = 0;

    /**
     * @brief Close and cleanup resources
     */
    virtual void Close() = 0;

    /**
     * @brief Get format-specific block size
     * @return Block size in bytes
     */
    virtual gsize GetBlockSize() const = 0;

    /**
     * @brief Get stride offset for reading
     * @return Stride offset
     */
    virtual gint64 GetStrideOffset() const = 0;

protected:
    /**
     * @brief Initialize format-specific parameters
     * @return true if initialization successful
     */
    virtual bool Initialize() = 0;
};

}  // namespace msf

#endif  // MSF_FORMAT_READER_HPP
