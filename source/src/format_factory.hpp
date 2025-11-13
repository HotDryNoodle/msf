/**
 * @file format_factory.hpp
 * @brief C++ Format Factory Module for MSF Binary File Processing
 * @copyright Copyright (C) 2025 MSF Project
 */

#ifndef MSF_FORMAT_FACTORY_HPP
#define MSF_FORMAT_FACTORY_HPP

#include <memory>

#include "bin_file_src.h"
#include "format_reader.hpp"

namespace msf {

/**
 * @brief Template factory for creating format readers
 * 
 * This factory uses template specialization to create specific
 * format readers based on the RsRawFormat enum.
 */
class FormatFactory {
public:
    /**
     * @brief Create a format reader based on format type
     * @param format The raw format type
     * @return Unique pointer to format reader instance
     */
    template <RsRawFormat format>
    static std::unique_ptr<FormatReader> Create();

    /**
     * @brief Runtime factory method
     * @param format The raw format type
     * @return Unique pointer to format reader instance
     */
    static std::unique_ptr<FormatReader> CreateReader(RsRawFormat format);

private:
    FormatFactory() = default;  // Static factory only
    ~FormatFactory() = default;
};

// Template specializations will be defined in implementation file

}  // namespace msf

#endif  // MSF_FORMAT_FACTORY_HPP
