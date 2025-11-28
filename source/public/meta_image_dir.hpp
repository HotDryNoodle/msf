/* MSF Image Directory Meta Implementation
 * Copyright (C) 2025 MSF Project
 */

#ifndef __IMAGE_DIR_META_HPP__
#define __IMAGE_DIR_META_HPP__

#include "msf_export.hpp"
#include "msf_meta.hpp"
#include <string>
#include <cstring>

namespace msf {

class MSF_PUBLIC_API MetaImageDirImpl : public IMsfMeta {
public:
    std::string file_path; // Absolute path
    std::string rel_path;  // Relative path from scan root
    uint32_t width = 0;
    uint32_t height = 0;
    std::string format;

    MetaImageDirImpl() = default;
    virtual ~MetaImageDirImpl() = default;

    std::string GetMetaType() const override {
        return "meta_image_dir";
    }

    void* Serialize(size_t& out_size) const override {
        out_size = sizeof(uint32_t) + file_path.size() +
                   sizeof(uint32_t) + rel_path.size() +
                   sizeof(width) +
                   sizeof(height) +
                   sizeof(uint32_t) + format.size();

        guint8* buffer = (guint8*)g_malloc(out_size);
        if (!buffer) return nullptr;

        guint8* ptr = buffer;

        // file_path
        uint32_t path_len = file_path.size();
        std::memcpy(ptr, &path_len, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (path_len > 0) {
            std::memcpy(ptr, file_path.data(), path_len);
            ptr += path_len;
        }
        
        // rel_path
        uint32_t rel_len = rel_path.size();
        std::memcpy(ptr, &rel_len, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (rel_len > 0) {
            std::memcpy(ptr, rel_path.data(), rel_len);
            ptr += rel_len;
        }

        // width
        std::memcpy(ptr, &width, sizeof(width));
        ptr += sizeof(width);

        // height
        std::memcpy(ptr, &height, sizeof(height));
        ptr += sizeof(height);

        // format
        uint32_t format_len = format.size();
        std::memcpy(ptr, &format_len, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (format_len > 0) {
            std::memcpy(ptr, format.data(), format_len);
            ptr += format_len;
        }

        return buffer;
    }

    bool Deserialize(const void* data, size_t size) override {
        if (!data || size == 0) return false;

        const guint8* ptr = (const guint8*)data;
        const guint8* end = ptr + size;

        // file_path
        if (ptr + sizeof(uint32_t) > end) return false;
        uint32_t path_len;
        std::memcpy(&path_len, ptr, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (path_len > 0) {
            if (ptr + path_len > end) return false;
            file_path.assign((const char*)ptr, path_len);
            ptr += path_len;
        }
        
        // rel_path
        if (ptr + sizeof(uint32_t) > end) return false;
        uint32_t rel_len;
        std::memcpy(&rel_len, ptr, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (rel_len > 0) {
            if (ptr + rel_len > end) return false;
            rel_path.assign((const char*)ptr, rel_len);
            ptr += rel_len;
        }

        // width
        if (ptr + sizeof(width) > end) return false;
        std::memcpy(&width, ptr, sizeof(width));
        ptr += sizeof(width);

        // height
        if (ptr + sizeof(height) > end) return false;
        std::memcpy(&height, ptr, sizeof(height));
        ptr += sizeof(height);

        // format
        if (ptr + sizeof(uint32_t) > end) return false;
        uint32_t format_len;
        std::memcpy(&format_len, ptr, sizeof(uint32_t));
        ptr += sizeof(uint32_t);
        if (format_len > 0) {
            if (ptr + format_len > end) return false;
            format.assign((const char*)ptr, format_len);
            ptr += format_len;
        }

        return true;
    }
};

} // namespace msf

#endif // __IMAGE_DIR_META_HPP__
