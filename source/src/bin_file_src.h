/* MSF Binary File Source
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef __BIN_FILE_SRC_H__
#define __BIN_FILE_SRC_H__

#include "rs_raw_src.h"
#include <stdio.h>

G_BEGIN_DECLS

/* Remote sensing raw data format enumeration */
typedef enum {
    RS_RAW_FORMAT_UNKNOWN,
    RS_RAW_FORMAT_CDG0_0,    /* Default format */
    RS_RAW_FORMAT_CDG0_1,
    RS_RAW_FORMAT_CDG1_0
} RsRawFormat;

/* Format Factory C API Interface */
typedef void* FormatFactoryHandle;

#define GST_TYPE_BIN_FILE_SRC (bin_file_src_get_type())
G_DECLARE_FINAL_TYPE(BinFileSrc, bin_file_src, MSF, BIN_FILE_SRC, RsRawSrc)

struct _BinFileSrc {
    RsRawSrc parent;
    
    /* File handling - 文件操作 */
    FILE *file;                      /* 文件指针 */
    gsize file_size;                 /* 文件大小 */
    gint64 current_offset;           /* 当前读取偏移 */
    gint64 stride_offset;            /* 读取步长偏移 */
    gboolean is_eos;                 /* 是否到达文件结束 */
    gboolean has_header;             /* 是否有文件头 */
    gsize header_size;               /* 文件头大小 */
    
    /* 读入数据缓存 */
    GstBuffer* read_buf;             /* 读取缓冲区 */
    gsize each_block_size;           /* 每个数据块大小 */
    
    /* 格式工厂进行格式转换 */
    FormatFactoryHandle factory_handle;            /* 格式工厂句柄 */
    RsRawFormat file_format;         /* 文件格式类型 */
    /* 缓存好的 caps */
    GstCaps  *cached_caps;
};

/* Public properties beyond base class - only expose these three */
enum {
    BIN_FILE_SRC_PROP_CURRENT_OFFSET = RS_RAW_SRC_PROP_LAST,
    BIN_FILE_SRC_PROP_STRIDE_OFFSET,
    BIN_FILE_SRC_PROP_FILE_FORMAT
};


FormatFactoryHandle format_factory_create(RsRawFormat format);
void format_factory_destroy(FormatFactoryHandle handle);
void set_binfilesrc_property(FormatFactoryHandle handle, BinFileSrc* src); 
GstBuffer* format_factory_process_data(FormatFactoryHandle handle,
                                       const guint8* data,
                                       gsize size,
                                       GstCaps* caps);

G_END_DECLS

#endif /* __BIN_FILE_SRC_H__ */
