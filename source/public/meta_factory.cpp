/* MSF Meta Factory
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#include "meta_factory.hpp"
// 如果GLib版本低于2.68，则定义g_memdup2

namespace msf {

MetaFactory& MetaFactory::GetInstance() {
    static MetaFactory instance_;  // C++11 保证线程安全初始化
    return instance_;
}

}

