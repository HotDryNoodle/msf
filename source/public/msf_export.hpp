/* MSF Export Macros for Cross-Platform DLL Support
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef MSF_EXPORT_HPP
#define MSF_EXPORT_HPP

#ifdef _WIN32
    /* Windows MSVC: 需要显式导出符号才能生成 .lib 导入库 */
    #ifdef MSF_PUBLIC_BUILDING
        /* 构建 msfpublic.dll 时：导出符号 */
        #define MSF_PUBLIC_API __declspec(dllexport)
    #else
        /* 使用 msfpublic.dll 时：导入符号 */
        #define MSF_PUBLIC_API __declspec(dllimport)
    #endif
#else
    /* Linux/macOS GCC/Clang: 使用 visibility 属性 */
    #define MSF_PUBLIC_API __attribute__((visibility("default")))
#endif

#endif /* MSF_EXPORT_HPP */

