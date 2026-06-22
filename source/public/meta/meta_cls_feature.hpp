/* MSF Classification Feature Meta Implementation */

#ifndef __META_CLS_FEATURE_HPP__
#define __META_CLS_FEATURE_HPP__

#include "../msf_export.hpp"
#include "msf_meta.hpp"
#include <vector>
#include <cstring>
#include <gst/gst.h>

namespace msf {

struct MSF_API ClsFeatureObject {
    int class_id = -1;
    float confidence = 0.0f;
    std::vector<float> feature; // normalized embedding
};

class MSF_API MetaClsFeatureImpl : public IMsfMeta {
public:
    size_t feature_count = 0;
    std::vector<ClsFeatureObject> features;

    MetaClsFeatureImpl() = default;
    ~MetaClsFeatureImpl() override = default;

    std::string GetMetaType() const override { return "meta_cls_feature"; }

    void* Serialize(size_t& out_size) const override {
        // layout: feature_count | for each: class_id | confidence | feature_len | feature_data
        size_t total = sizeof(size_t);
        for (const auto& f : features) {
            total += sizeof(int);               // class_id
            total += sizeof(float);             // confidence
            total += sizeof(uint32_t);          // feature length
            total += sizeof(float) * f.feature.size();
        }

        out_size = total;
        guint8* buffer = (guint8*)g_malloc(out_size);
        if (!buffer) {
            return nullptr;
        }

        guint8* ptr = buffer;
        std::memcpy(ptr, &feature_count, sizeof(size_t));
        ptr += sizeof(size_t);

        for (const auto& f : features) {
            std::memcpy(ptr, &f.class_id, sizeof(int));
            ptr += sizeof(int);

            std::memcpy(ptr, &f.confidence, sizeof(float));
            ptr += sizeof(float);

            uint32_t len = static_cast<uint32_t>(f.feature.size());
            std::memcpy(ptr, &len, sizeof(uint32_t));
            ptr += sizeof(uint32_t);

            if (len > 0) {
                std::memcpy(ptr, f.feature.data(), sizeof(float) * len);
                ptr += sizeof(float) * len;
            }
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
        std::memcpy(&feature_count, ptr, sizeof(size_t));
        ptr += sizeof(size_t);

        features.resize(feature_count);
        for (size_t i = 0; i < feature_count; ++i) {
            if (ptr + sizeof(int) + sizeof(float) + sizeof(uint32_t) > end) {
                return false;
            }
            std::memcpy(&features[i].class_id, ptr, sizeof(int));
            ptr += sizeof(int);

            std::memcpy(&features[i].confidence, ptr, sizeof(float));
            ptr += sizeof(float);

            uint32_t len = 0;
            std::memcpy(&len, ptr, sizeof(uint32_t));
            ptr += sizeof(uint32_t);

            if (len > 0) {
                if (ptr + sizeof(float) * len > end) {
                    return false;
                }
                features[i].feature.resize(len);
                std::memcpy(features[i].feature.data(), ptr, sizeof(float) * len);
                ptr += sizeof(float) * len;
            } else {
                features[i].feature.clear();
            }
        }
        return true;
    }
};

} // namespace msf

#endif // __META_CLS_FEATURE_HPP__


