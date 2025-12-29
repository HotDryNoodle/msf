/* MSF Detection Meta Implementation
 * Copyright (C) 2025 MSF Project
 */

#ifndef __META_DETECT_HPP__
#define __META_DETECT_HPP__

#include "../msf_export.hpp"
#include "msf_meta.hpp"
#include <vector>
#include <cstring>
#include <gst/gst.h>

namespace msf {

struct MSF_API DetectObject {
    float bbox[4];    // x, y, w, h
    float confidence; // detection score
    int class_id;     // category id

    DetectObject() : bbox{0.f, 0.f, 0.f, 0.f}, confidence(0.f), class_id(-1) {}
    DetectObject(float x, float y, float w, float h, float conf, int cls_id)
        : bbox{x, y, w, h}, confidence(conf), class_id(cls_id) {}
};

class MSF_API MetaDetectImpl : public IMsfMeta {
public:
    size_t detect_count = 0;
    std::vector<DetectObject> detects;

    MetaDetectImpl() = default;
    ~MetaDetectImpl() override = default;

    std::string GetMetaType() const override { return "meta_detect"; }

    void* Serialize(size_t& out_size) const override {
        out_size = sizeof(size_t) + detects.size() * sizeof(DetectObject);
        guint8* buffer = (guint8*)g_malloc(out_size);
        if (!buffer) {
            return nullptr;
        }

        guint8* ptr = buffer;
        std::memcpy(ptr, &detect_count, sizeof(size_t));
        ptr += sizeof(size_t);

        if (detect_count > 0 && !detects.empty()) {
            std::memcpy(ptr, detects.data(), detects.size() * sizeof(DetectObject));
        }
        return buffer;
    }

    bool Deserialize(const void* data, size_t size) override {
        if (!data || size == 0) {
            return false;
        }

        const guint8* ptr = (const guint8*)data;
        const guint8* end = ptr + size;

        if (ptr + sizeof(size_t) > end) {
            return false;
        }
        std::memcpy(&detect_count, ptr, sizeof(size_t));
        ptr += sizeof(size_t);

        if (detect_count > 0) {
            size_t expected = detect_count * sizeof(DetectObject);
            if (ptr + expected > end) {
                return false;
            }
            detects.resize(detect_count);
            std::memcpy(detects.data(), ptr, expected);
            ptr += expected;
        } else {
            detects.clear();
        }
        return true;
    }
};

} // namespace msf

#endif // __META_DETECT_HPP__


