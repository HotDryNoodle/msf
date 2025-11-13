/* MSF Property System Implementation
 * Copyright (C) 2025 MSF Project
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#include "property_system.hpp"
#include <sstream>
#include <algorithm>

namespace msf {

std::string PropertyValue::ToString() const {
    switch (type_) {
        case PROPERTY_TYPE_STRING:
            return data_.GetString();
        case PROPERTY_TYPE_INTEGER:
            return std::to_string(data_.GetInt());
        case PROPERTY_TYPE_FLOAT:
            return std::to_string(data_.GetFloat());
        case PROPERTY_TYPE_BOOLEAN:
            return data_.GetBool() ? "true" : "false";
        default:
            return "";
    }
}

bool PropertyValue::FromString(const std::string& str) {
    switch (type_) {
        case PROPERTY_TYPE_STRING:
            data_ = PropertyValueVariant(str);
            return true;
        case PROPERTY_TYPE_INTEGER: {
            try {
                int value = std::stoi(str);
                data_ = PropertyValueVariant(value);
                return true;
            } catch (const std::exception&) {
                return false;
            }
        }
        case PROPERTY_TYPE_FLOAT: {
            try {
                float value = std::stof(str);
                data_ = PropertyValueVariant(value);
                return true;
            } catch (const std::exception&) {
                return false;
            }
        }
        case PROPERTY_TYPE_BOOLEAN: {
            std::string lower_str = str;
            std::transform(lower_str.begin(), lower_str.end(), lower_str.begin(), ::tolower);
            if (lower_str == "true" || lower_str == "1" || lower_str == "yes" || lower_str == "on") {
                data_ = PropertyValueVariant(true);
                return true;
            } else if (lower_str == "false" || lower_str == "0" || lower_str == "no" || lower_str == "off") {
                data_ = PropertyValueVariant(false);
                return true;
            }
            return false;
        }
        default:
            return false;
    }
}

bool PropertyDefinition::ValidateValue(const PropertyValue& value) const {
    // Check type match
    if (value.GetType() != type) {
        return false;
    }
    
    // Check range constraints
    if (min_value.has_value()) {
        switch (type) {
            case PROPERTY_TYPE_INTEGER:
                if (value.Get<int>() < min_value->Get<int>()) {
                    return false;
                }
                break;
            case PROPERTY_TYPE_FLOAT:
                if (value.Get<float>() < min_value->Get<float>()) {
                    return false;
                }
                break;
            default:
                break;
        }
    }
    
    if (max_value.has_value()) {
        switch (type) {
            case PROPERTY_TYPE_INTEGER:
                if (value.Get<int>() > max_value->Get<int>()) {
                    return false;
                }
                break;
            case PROPERTY_TYPE_FLOAT:
                if (value.Get<float>() > max_value->Get<float>()) {
                    return false;
                }
                break;
            default:
                break;
        }
    }
    
    // Check enum constraints
    if (!enum_values.empty()) {
        bool found = false;
        for (const auto& enum_val : enum_values) {
            if (value == enum_val) {
                found = true;
                break;
            }
        }
        if (!found) {
            return false;
        }
    }
    
    // Check custom validator
    if (custom_validator && !custom_validator(value)) {
        return false;
    }
    
    return true;
}

} // namespace msf


