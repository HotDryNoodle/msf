/* MSF Logger - Predefined Log Categories
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef MSF_PREDEFINED_CATEGORIES_HPP
#define MSF_PREDEFINED_CATEGORIES_HPP

#include "log_category.hpp"

namespace msf {
namespace log {

/**
 * @brief 获取预定义的 FILTER 分类（Filter 模块）
 */
MSF_API LogCategory* GetFilterCategory();

/**
 * @brief 获取预定义的 SRC 分类（Source 模块）
 */
MSF_API LogCategory* GetSrcCategory();

/**
 * @brief 获取预定义的 SINK 分类（Sink 模块）
 */
MSF_API LogCategory* GetSinkCategory();

}  // namespace log
}  // namespace msf

#endif  // MSF_PREDEFINED_CATEGORIES_HPP
