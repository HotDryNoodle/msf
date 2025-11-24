/**
 * @file format_reader_interface.hpp
 * @brief Interface for format readers
 * @copyright Copyright (C) 2025 MSF Project
 */

#ifndef MSF_FORMAT_READER_INTERFACE_HPP
#define MSF_FORMAT_READER_INTERFACE_HPP

#include <memory>
#include <string>

extern "C" {
#include <gst/gst.h>
#include <gst/video/video.h>
}

#include "../public/property_system.hpp"

namespace msf {

// Forward declaration
class FormatFactory;

/**
 * @brief Abstract interface for format readers
 * 
 * This interface defines the standard contract for reading different
 * remote sensing data formats. Similar to IAlgorithmProcessor, it supports
 * property system, lifecycle management, and data processing abstraction.
 */
class IFormatReader {
    friend class FormatFactory;  // Allow factory to call Initialize()
    
public:
    IFormatReader()          = default;
    virtual ~IFormatReader() = default;

    // Non-copyable
    IFormatReader(const IFormatReader&)            = delete;
    IFormatReader& operator=(const IFormatReader&) = delete;
    
    // Movable
    IFormatReader(IFormatReader&&)                 = default;
    IFormatReader& operator=(IFormatReader&&)      = default;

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
     * @brief Close and cleanup resources
     */
    virtual void Close() {}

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
    
    /**
     * @brief Check if format has file header
     * @return true if format has header
     */
    virtual bool HasHeader() const { return false; }
    
    /**
     * @brief Get header size if format has header
     * @return Header size in bytes
     */
    virtual gsize GetHeaderSize() const { return 0; }

    /**
     * @brief Get property definitions for this format
     * @return Vector of property definitions
     */
    virtual PropertyDefinitions GetPropertyDefinitions() const = 0;

    /**
     * @brief Set a property value
     * @param name Property name
     * @param value Property value
     * @return true if property was set successfully
     */
    virtual bool SetProperty(const std::string& name, const PropertyValue& value) = 0;

    /**
     * @brief Get a property value
     * @param name Property name
     * @return Property value
     */
    virtual PropertyValue GetProperty(const std::string& name) const = 0;

    /**
     * @brief Get GStreamer caps for the output format
     * 
     * This method allows each format reader to define its own output format
     * based on its current configuration (e.g., image dimensions, pixel format).
     * The returned caps should be newly allocated with a reference count of 1.
     * 
     * @return GstCaps* describing the output format (caller takes ownership)
     */
    virtual GstCaps* GetCaps() = 0;

protected:
    /**
     * @brief Initialize format-specific parameters
     * @return true if initialization successful
     */
    virtual bool Initialize() = 0;
};

}  // namespace msf

#endif  // MSF_FORMAT_READER_INTERFACE_HPP

