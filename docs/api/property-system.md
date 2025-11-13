# 属性系统 API

属性系统提供类型安全的参数配置机制。

## 核心类型

### PropertyType

```cpp
enum class PropertyType {
    PROPERTY_TYPE_STRING,
    PROPERTY_TYPE_INTEGER,
    PROPERTY_TYPE_FLOAT,
    PROPERTY_TYPE_BOOLEAN
};
```

### PropertyValue

```cpp
class PropertyValue {
public:
    PropertyValue();
    PropertyValue(const std::string& v);
    PropertyValue(int v);
    PropertyValue(float v);
    PropertyValue(bool v);
    
    PropertyType GetType() const;
    template<typename T> T Get() const;
    std::string ToString() const;
};
```

### PropertyDefinition

```cpp
struct PropertyDefinition {
    std::string name;
    PropertyType type;
    PropertyValue default_value;
    std::string description;
    std::optional<PropertyValue> min_value;
    std::optional<PropertyValue> max_value;
    bool ValidateValue(const PropertyValue& value) const;
};
```

## 使用示例

参考 [属性系统开发指南](/development/property-system)。

