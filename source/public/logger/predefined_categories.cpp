/* MSF Logger - Predefined Log Categories Implementation
 * Copyright (C) 2025 MSF Project
 */

#include "predefined_categories.hpp"

#include "log_category_registry.hpp"

namespace msf {
namespace log {

namespace {

LogCategory* EnsureRegistered(LogCategory& category) {
    static bool registered = [&category]() {
        LogCategoryRegistry::GetInstance().Register(&category);
        return true;
    }();
    (void)registered;
    return &category;
}

}  // namespace

LogCategory* GetFilterCategory() {
    static LogCategory category("filter", "MSF Filter Module", LogLevel::Debug);
    return EnsureRegistered(category);
}

LogCategory* GetSrcCategory() {
    static LogCategory category("src", "MSF Source Module", LogLevel::Debug);
    return EnsureRegistered(category);
}

LogCategory* GetSinkCategory() {
    static LogCategory category("sink", "MSF Sink Module", LogLevel::Debug);
    return EnsureRegistered(category);
}

}  // namespace log
}  // namespace msf
