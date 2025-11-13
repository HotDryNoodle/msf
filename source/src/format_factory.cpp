/**
 * @file format_factory.cpp
 * @brief C++ Format Factory Implementation
 * @copyright Copyright (C) 2025 MSF Project
 */

#include "format_factory.hpp"

#include <memory>

#include "cdg00_reader.hpp"

namespace msf {

// Template specializations for different formats
template <>
std::unique_ptr<FormatReader> FormatFactory::Create<RS_RAW_FORMAT_CDG0_0>() {
    return std::make_unique<CDG00Reader>();
}

template <>
std::unique_ptr<FormatReader> FormatFactory::Create<RS_RAW_FORMAT_CDG0_1>() {
    // CDG0_1 format - future implementation
    // For now, return nullptr
    return nullptr;
}

template <>
std::unique_ptr<FormatReader> FormatFactory::Create<RS_RAW_FORMAT_CDG1_0>() {
    // CDG1_0 format - future implementation  
    // For now, return nullptr
    return nullptr;
}

template <>
std::unique_ptr<FormatReader> FormatFactory::Create<RS_RAW_FORMAT_UNKNOWN>() {
    // Unknown format - return nullptr
    return nullptr;
}

std::unique_ptr<FormatReader> FormatFactory::CreateReader(RsRawFormat format) {
    std::unique_ptr<FormatReader> reader;
    switch (format) {
        case RS_RAW_FORMAT_CDG0_0:
            reader = Create<RS_RAW_FORMAT_CDG0_0>();
            break;
        case RS_RAW_FORMAT_CDG0_1:
            reader = Create<RS_RAW_FORMAT_CDG0_1>();
            break;
        case RS_RAW_FORMAT_CDG1_0:
            reader = Create<RS_RAW_FORMAT_CDG1_0>();
            break;
        case RS_RAW_FORMAT_UNKNOWN:
        default:
            reader = Create<RS_RAW_FORMAT_UNKNOWN>();
            break;
    }
    
    // Initialize the reader before returning
    if (reader && !reader->Initialize()) {
        return nullptr;
    }
    return reader;
}

}  // namespace msf
