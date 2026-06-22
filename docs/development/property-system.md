# 插件属性系统

MSF 提供了完整的属性系统，实现 C++ 算法参数与 GStreamer GObject 属性系统的无缝桥接。

## 为什么需要属性系统？

### 问题背景

在 MSF 框架中存在两个层次：
1. **GStreamer 插件层** (C 语言，GObject 属性系统)
2. **算法实现层** (C++，类成员变量)

如何让用户通过 GStreamer 管道配置 C++ 算法的参数？

### 解决方案

MSF 属性系统通过以下机制实现桥接：
- **PropertyValue**: 类型安全的属性值容器
- **PropertyDefinition**: 属性定义和验证
- **IAlgorithmProcessor**: 统一的属性访问接口
- **自动注册**: 编译时自动生成 GObject 属性

## 系统架构

```plantuml
@startuml
!theme plain

package "GStreamer插件层" {
    class AlgorithmElement {
        + algorithm-type: String
        + enabled: Boolean
    }
    
    class Yolov8DetectionElement {
        + model-path: String
        + input-size: Integer
        + confidence-threshold: Float
        + nms-threshold: Float
        + use-mps: Boolean
    }
}

package "C++属性系统" {
    class PropertyValue {
        + GetType(): PropertyType
        + Get<T>(): T
        + ToString(): String
    }
    
    class PropertyDefinition {
        + name: String
        + type: PropertyType
        + default_value: PropertyValue
        + description: String
        + ValidateValue(value): Boolean
    }
}

package "算法实现层" {
    class Yolov8Processor {
        - model_path_: String
        - input_size_: int
        - conf_threshold_: float
        + GetPropertyDefinitions(): PropertyDefinitions
        + SetProperty(name, value): Boolean
        + GetProperty(name): PropertyValue
    }
}

AlgorithmElement <|-- Yolov8DetectionElement
Yolov8Processor --> PropertyValue
Yolov8Processor --> PropertyDefinition
Yolov8DetectionElement ..> Yolov8Processor : 使用

@enduml
```

## 核心类型

### PropertyType 枚举

```cpp
enum class PropertyType {
    PROPERTY_TYPE_STRING,     // 字符串
    PROPERTY_TYPE_INTEGER,    // 整数
    PROPERTY_TYPE_FLOAT,      // 浮点数
    PROPERTY_TYPE_BOOLEAN     // 布尔值
};
```

### PropertyValue 类

属性值的类型安全容器。

```cpp
class PropertyValue {
public:
    // 构造函数
    PropertyValue();  // 默认构造
    PropertyValue(const std::string& v);  // 字符串
    PropertyValue(const char* v);         // C字符串
    PropertyValue(int v);                 // 整数
    PropertyValue(float v);               // 浮点数
    PropertyValue(bool v);                // 布尔值
    
    // 访问方法
    PropertyType GetType() const;
    template<typename T> T Get() const;
    
    // 转换方法
    std::string ToString() const;
    bool FromString(const std::string& str);
};
```

**使用示例：**

```cpp
// 创建属性值
PropertyValue str_val("hello");
PropertyValue int_val(42);
PropertyValue float_val(3.14f);
PropertyValue bool_val(true);

// 获取值
std::string s = str_val.Get<std::string>();
int i = int_val.Get<int>();
float f = float_val.Get<float>();
bool b = bool_val.Get<bool>();

// 转换为字符串
std::string str = int_val.ToString();  // "42"
```

### PropertyDefinition 结构

属性的完整定义。

```cpp
struct PropertyDefinition {
    std::string name;               // 属性名称
    PropertyType type;              // 属性类型
    PropertyValue default_value;    // 默认值
    std::string description;        // 描述
    
    // 可选：值范围限制
    std::optional<PropertyValue> min_value;
    std::optional<PropertyValue> max_value;
    
    // 验证函数
    bool ValidateValue(const PropertyValue& value) const;
};
```

## 在算法处理器中使用

### 步骤 1: 声明属性相关方法

在处理器头文件中：

```cpp
class MyProcessor : public IAlgorithmProcessor {
public:
    // ... 其他方法 ...
    
    // 属性系统接口
    PropertyDefinitions GetPropertyDefinitions() const override;
    bool SetProperty(const std::string& name, const PropertyValue& value) override;
    PropertyValue GetProperty(const std::string& name) const override;
    
private:
    // 可配置属性
    std::string model_path_;
    int input_size_;
    float threshold_;
    bool use_gpu_;
};
```

### 步骤 2: 实现 GetPropertyDefinitions

定义所有可配置的属性：

```cpp
PropertyDefinitions MyProcessor::GetPropertyDefinitions() const
{
    PropertyDefinitions props;
    
    // 字符串属性：模型路径
    PropertyDefinition model_path_prop;
    model_path_prop.name = "model-path";
    model_path_prop.type = PROPERTY_TYPE_STRING;
    model_path_prop.default_value = PropertyValue("data/model.torchscript");
    model_path_prop.description = "Path to the model file";
    props.push_back(model_path_prop);
    
    // 整数属性：输入大小
    PropertyDefinition input_size_prop;
    input_size_prop.name = "input-size";
    input_size_prop.type = PROPERTY_TYPE_INTEGER;
    input_size_prop.default_value = PropertyValue(640);
    input_size_prop.description = "Input image size";
    input_size_prop.min_value = PropertyValue(320);
    input_size_prop.max_value = PropertyValue(1280);
    props.push_back(input_size_prop);
    
    // 浮点属性：阈值
    PropertyDefinition threshold_prop;
    threshold_prop.name = "confidence-threshold";
    threshold_prop.type = PROPERTY_TYPE_FLOAT;
    threshold_prop.default_value = PropertyValue(0.5f);
    threshold_prop.description = "Confidence threshold";
    threshold_prop.min_value = PropertyValue(0.0f);
    threshold_prop.max_value = PropertyValue(1.0f);
    props.push_back(threshold_prop);
    
    // 布尔属性：使用GPU
    PropertyDefinition gpu_prop;
    gpu_prop.name = "use-gpu";
    gpu_prop.type = PROPERTY_TYPE_BOOLEAN;
    gpu_prop.default_value = PropertyValue(true);
    gpu_prop.description = "Enable GPU acceleration";
    props.push_back(gpu_prop);
    
    return props;
}
```

### 步骤 3: 实现 SetProperty

处理属性设置：

```cpp
bool MyProcessor::SetProperty(const std::string& name, const PropertyValue& value)
{
    if (name == "model-path") {
        model_path_ = value.Get<std::string>();
        GST_INFO("Model path set to: %s", model_path_.c_str());
        // 可能需要重新加载模型
        return LoadModel(model_path_);
    }
    else if (name == "input-size") {
        input_size_ = value.Get<int>();
        GST_INFO("Input size set to: %d", input_size_);
        return true;
    }
    else if (name == "confidence-threshold") {
        threshold_ = value.Get<float>();
        GST_INFO("Threshold set to: %f", threshold_);
        return true;
    }
    else if (name == "use-gpu") {
        use_gpu_ = value.Get<bool>();
        GST_INFO("Use GPU: %s", use_gpu_ ? "true" : "false");
        return true;
    }
    
    GST_WARNING("Unknown property: %s", name.c_str());
    return false;
}
```

### 步骤 4: 实现 GetProperty

处理属性获取：

```cpp
PropertyValue MyProcessor::GetProperty(const std::string& name) const
{
    if (name == "model-path") {
        return PropertyValue(model_path_);
    }
    else if (name == "input-size") {
        return PropertyValue(input_size_);
    }
    else if (name == "confidence-threshold") {
        return PropertyValue(threshold_);
    }
    else if (name == "use-gpu") {
        return PropertyValue(use_gpu_);
    }
    
    GST_WARNING("Unknown property: %s", name.c_str());
    return PropertyValue();  // 返回空值
}
```

## 属性注册与访问流程

```plantuml
@startuml
!theme plain

participant "GStreamer" as GST
participant "AlgorithmElement" as Elem
participant "Processor" as Proc
participant "PropertySystem" as Props

== 初始化阶段 ==

GST -> Elem: class_init()
activate Elem

Elem -> Proc: GetPropertyDefinitions()
activate Proc
Proc --> Elem: PropertyDefinitions
deactivate Proc

Elem -> Elem: 为每个属性调用\ng_object_class_install_property()

deactivate Elem

== 运行时属性设置 ==

GST -> Elem: set_property(name, GValue)
activate Elem

Elem -> Props: ConvertGValueToPropertyValue(GValue)
activate Props
Props --> Elem: PropertyValue
deactivate Props

Elem -> Proc: SetProperty(name, PropertyValue)
activate Proc
Proc -> Proc: 更新内部变量
Proc --> Elem: success
deactivate Proc

Elem --> GST: 完成
deactivate Elem

== 运行时属性获取 ==

GST -> Elem: get_property(name, GValue)
activate Elem

Elem -> Proc: GetProperty(name)
activate Proc
Proc --> Elem: PropertyValue
deactivate Proc

Elem -> Props: ConvertPropertyValueToGValue(PropertyValue)
activate Props
Props --> Elem: GValue
deactivate Props

Elem --> GST: 完成
deactivate Elem

@enduml
```

## 在 GStreamer 管道中使用

### 命令行设置属性

```bash
gst-launch-1.0 \
    filesrc location=input.mp4 ! \
    decodebin ! \
    myprocessor \
        model-path=data/model.pt \
        input-size=640 \
        confidence-threshold=0.6 \
        use-gpu=true ! \
    autovideosink
```

### 在代码中设置属性

```c
// C 代码
GstElement *processor = gst_element_factory_make("myprocessor", NULL);

g_object_set(processor,
    "model-path", "data/model.pt",
    "input-size", 640,
    "confidence-threshold", 0.6,
    "use-gpu", TRUE,
    NULL);
```

```cpp
// C++ 代码
auto processor = gst_element_factory_make("myprocessor", nullptr);

g_object_set(processor,
    "model-path", "data/model.pt",
    "input-size", 640,
    "confidence-threshold", 0.6f,
    "use-gpu", TRUE,
    nullptr);
```

### 查询元素属性

```bash
# 查看所有属性
gst-inspect-1.0 myprocessor

# 输出示例：
# Element Properties:
#   model-path          : Path to the model file
#                         String. Default: "data/model.torchscript"
#   input-size          : Input image size
#                         Integer. Range: 320 - 1280 Default: 640
#   confidence-threshold: Confidence threshold
#                         Float. Range: 0.0 - 1.0 Default: 0.5
#   use-gpu             : Enable GPU acceleration
#                         Boolean. Default: true
```

## 属性验证

### 自动验证

PropertyDefinition 支持自动验证：

```cpp
PropertyDefinition threshold_prop;
threshold_prop.name = "threshold";
threshold_prop.type = PROPERTY_TYPE_FLOAT;
threshold_prop.default_value = PropertyValue(0.5f);
threshold_prop.min_value = PropertyValue(0.0f);  // 最小值
threshold_prop.max_value = PropertyValue(1.0f);  // 最大值

// 验证
PropertyValue test_value(1.5f);
if (!threshold_prop.ValidateValue(test_value)) {
    // 值超出范围，验证失败
}
```

### 自定义验证

可以添加自定义验证逻辑：

```cpp
bool MyProcessor::SetProperty(const std::string& name, const PropertyValue& value)
{
    if (name == "model-path") {
        std::string path = value.Get<std::string>();
        
        // 自定义验证：检查文件是否存在
        std::ifstream file(path);
        if (!file.good()) {
            GST_ERROR("Model file not found: %s", path.c_str());
            return false;
        }
        
        model_path_ = path;
        return LoadModel(model_path_);
    }
    
    // ... 其他属性 ...
}
```

## 最佳实践

### 1. 属性命名

使用 kebab-case 风格：

```cpp
// ✅ 推荐
"model-path"
"input-size"
"confidence-threshold"

// ❌ 不推荐
"modelPath"
"InputSize"
"confidence_threshold"
```

### 2. 提供默认值

所有属性都应该有合理的默认值：

```cpp
PropertyDefinition prop;
prop.name = "threshold";
prop.type = PROPERTY_TYPE_FLOAT;
prop.default_value = PropertyValue(0.5f);  // ✅ 提供默认值
```

### 3. 添加描述

清晰的描述有助于用户理解：

```cpp
prop.description = "Confidence threshold for object detection (0.0-1.0)";
```

### 4. 设置合理范围

为数值属性设置min/max：

```cpp
prop.min_value = PropertyValue(0.0f);
prop.max_value = PropertyValue(1.0f);
```

### 5. 处理属性变更

属性变更时可能需要重新配置：

```cpp
bool MyProcessor::SetProperty(const std::string& name, const PropertyValue& value)
{
    if (name == "model-path") {
        model_path_ = value.Get<std::string>();
        
        // 重新加载模型
        if (is_initialized_) {
            return ReloadModel();
        }
        return true;
    }
    // ...
}
```

## 调试属性问题

### 启用调试日志

```bash
export GST_DEBUG=myprocessor:5

gst-launch-1.0 ... myprocessor model-path=test.pt ...
```

### 查看属性设置

```bash
# 在管道中查看属性
gst-launch-1.0 -v ... myprocessor model-path=test.pt ...

# -v 选项会显示所有属性设置
```

### 验证属性类型

确保属性类型匹配：

```cpp
// ❌ 错误：类型不匹配
g_object_set(processor, "input-size", "640", NULL);  // 字符串而非整数

// ✅ 正确
g_object_set(processor, "input-size", 640, NULL);
```

## 下一步

- 查看 [算法工厂模式](/development/algorithm-factory) 了解处理器注册
- 阅读 [API 参考](/api/property-system) 了解详细接口文档
- 研究 [YOLOv8 示例](/examples/yolov8-detection) 学习实际应用

