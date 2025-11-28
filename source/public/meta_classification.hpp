/* MSF Classification Meta Implementation
 * Copyright (C) 2025 MSF Project
 */

#ifndef __CLASSIFICATION_META_HPP__
#define __CLASSIFICATION_META_HPP__

#include "msf_export.hpp"
#include "msf_meta.hpp"
#include <string>
#include <cstring>

namespace msf {

class MSF_PUBLIC_API MetaClassificationImpl : public IMsfMeta {
public:
    int class_id = -1;
    std::string label;
    float confidence = 0.0f;

    MetaClassificationImpl() = default;
    virtual ~MetaClassificationImpl() = default;

    std::string GetMetaType() const override {
        return "meta_classification";
    }

    void* Serialize(size_t& out_size) const override {
        out_size = sizeof(int) +
                   sizeof(uint32_t) + label.size() +
                   sizeof(float);

        guint8* buffer = (guint8*)g_malloc(out_size);
        if (!buffer) return nullptr;

        guint8* ptr = buffer;

        // class_id
        std::memcpy(ptr, &class_id, sizeof(int));
        ptr += sizeof(int);

        // label
        uint32_t label_len = label.size();
        std::memcpy(ptr, &label_len, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (label_len > 0) {
            std::memcpy(ptr, label.data(), label_len);
            ptr += label_len;
        }

        // confidence
        std::memcpy(ptr, &confidence, sizeof(float));
        ptr += sizeof(float);

        return buffer;
    }

    bool Deserialize(const void* data, size_t size) override {
        if (!data || size == 0) return false;

        const guint8* ptr = (const guint8*)data;
        const guint8* end = ptr + size;

        // class_id
        if (ptr + sizeof(int) > end) return false;
        std::memcpy(&class_id, ptr, sizeof(int));
        ptr += sizeof(int);

        // label
        if (ptr + sizeof(uint32_t) > end) return false;
        uint32_t label_len;
        std::memcpy(&label_len, ptr, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (label_len > 0) {
            if (ptr + label_len > end) return false;
            label.assign((const char*)ptr, label_len);
            ptr += label_len;
        }

        // confidence
        if (ptr + sizeof(float) > end) return false;
        std::memcpy(&confidence, ptr, sizeof(float));
        ptr += sizeof(float);

        return true;
    }
};

} // namespace msf

#endif // __CLASSIFICATION_META_HPP__

