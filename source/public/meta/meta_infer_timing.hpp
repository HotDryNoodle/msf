/* MSF Infer Timing Meta Implementation
 * Copyright (C) 2025 MSF Project
 */

#ifndef __META_INFER_TIMING_HPP__
#define __META_INFER_TIMING_HPP__

#include "../msf_export.hpp"
#include "msf_meta.hpp"
#include <cstdint>
#include <cstring>
#include <gst/gst.h>

namespace msf {

class MSF_API MetaInferTimingImpl : public IMsfMeta {
public:
    double infer_ms = 0.0;
    uint64_t tile_count = 0;

    MetaInferTimingImpl() = default;
    ~MetaInferTimingImpl() override = default;

    std::string GetMetaType() const override { return "meta_infer_timing"; }

    void* Serialize(size_t& out_size) const override {
        out_size = sizeof(double) + sizeof(uint64_t);
        guint8* buffer = (guint8*)g_malloc(out_size);
        if (!buffer) {
            return nullptr;
        }

        guint8* ptr = buffer;
        std::memcpy(ptr, &infer_ms, sizeof(double));
        ptr += sizeof(double);
        std::memcpy(ptr, &tile_count, sizeof(uint64_t));
        return buffer;
    }

    bool Deserialize(const void* data, size_t size) override {
        if (!data || size < sizeof(double) + sizeof(uint64_t)) {
            return false;
        }

        const guint8* ptr = (const guint8*)data;
        std::memcpy(&infer_ms, ptr, sizeof(double));
        ptr += sizeof(double);
        std::memcpy(&tile_count, ptr, sizeof(uint64_t));
        return true;
    }
};

}  // namespace msf

#endif  // __META_INFER_TIMING_HPP__
