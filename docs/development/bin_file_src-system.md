# BinFileSrc 系统设计文档

## 概述

BinFileSrc 系统是 MSF 项目中用于读取二进制格式遥感数据的源元素框架。该系统采用工厂模式和属性系统，支持多种格式的自动注册和统一管理。

## 整体架构

### 架构图

```plantuml
@startuml
!theme aws-orange

package "GStreamer C Layer" {
  class CDG00Src {
    + parent: GstPushSrc
    - priv: CDG00SrcPrivate*
    --
    + create(): GstFlowReturn
    + start(): gboolean
    + stop(): gboolean
    + get_caps(): GstCaps*
    + set_property()
    + get_property()
  }
  
  class CDG00SrcPrivate {
    + impl: BinSrcImpl*
  }
}

package "C++ Implementation Layer" {
  class BinSrcImpl {
    - reader_: unique_ptr<IFormatReader>
    - location_: string
    - file_: FILE*
    - file_size_: gsize
    - current_offset_: gint64
    - is_eos_: bool
    - cached_caps_: GstCaps*
    - frame_number_: guint64
    --
    + SetLocation(path): bool
    + Start(): bool
    + Stop(): bool
    + Create(buffer): GstFlowReturn
    + GetCaps(): GstCaps*
    + SetCaps(caps): bool
    + GetReader(): IFormatReader*
    - OpenFile(): bool
    - CloseFile(): void
  }
}

package "Format Reader Layer" {
  interface IFormatReader {
    + {abstract} Initialize(): bool
    + {abstract} ReadHeader(): bool
    + {abstract} ProcessFrame(data, size, caps): GstBuffer*
    + {abstract} Close(): void
    + {abstract} GetBlockSize(): gsize
    + {abstract} GetStrideOffset(): gint64
    + {abstract} GetCaps(): GstCaps*
    + {abstract} GetPropertyDefinitions(): PropertyDefinitions
    + {abstract} SetProperty(name, value): bool
    + {abstract} GetProperty(name): PropertyValue
    + HasHeader(): bool
    + GetHeaderSize(): gsize
  }
  
  class CDG00Reader {
    - block_size_: gsize
    - stride_offset_: gint64
    - conversion_buffer_: vector<uint8>
    - initialized_: bool
    - channel_: CDG00Channel
    - stride_lines_: guint
    - image_width_: guint
    - image_height_: guint
    --
    + Initialize(): bool
    + ProcessFrame(data, size, caps): GstBuffer*
    + GetCaps(): GstCaps*
    + GetBlockSize(): gsize
    + GetStrideOffset(): gint64
    + SetProperty(name, value): bool
    + GetProperty(name): PropertyValue
    - RecalculateParameters(): void
    - ProcessVideoDataChannelP(): GstBuffer*
    - Convert10bitTo8bit(): gsize
    - ParseLineHeader(): bool
  }
}

package "Factory Layer" {
  class FormatFactory <<singleton>> {
    - registered_types_: map<string, CreatorFunc>
    - gst_element_infos_: map<string, GstBinSrcInfo>
    - registry_mutex_: mutex
    --
    + {static} GetInstance(): FormatFactory&
    + RegisterType(name, creator): void
    + RegisterTypeWithElement(name, creator, info): void
    + CreateReader(type): unique_ptr<IFormatReader>
    + RegisterAllGstElements(plugin): bool
    + IsRegistered(type): bool
    + GetRegisteredTypes(): vector<string>
    + GetGstElementInfos(): vector<GstBinSrcInfo>
  }
  
  class "DEFINE_GST_FORMAT_ELEMENT\n_WITH_PROPERTIES" as Macro {
    自动生成 GStreamer 元素
    - 元素类型定义
    - 属性注册和桥接
    - 生命周期管理
    - 自动注册到工厂
  }
}

CDG00Src *-- CDG00SrcPrivate
CDG00SrcPrivate *-- BinSrcImpl
BinSrcImpl o-- IFormatReader
IFormatReader <|.. CDG00Reader
FormatFactory ..> IFormatReader : creates
Macro ..> FormatFactory : registers
Macro ..> CDG00Src : generates

note right of IFormatReader
  统一的格式读取器接口
  - 支持属性系统
  - 生命周期管理
  - 数据处理抽象
  - Caps 生成
end note

note right of FormatFactory
  单例工厂模式
  - 线程安全
  - 自动注册
  - 类型安全创建
  - GStreamer 集成
end note

note right of CDG00Reader
  CDG0.0 格式实现
  - 10-bit 到 8-bit 转换
  - 行头解析
  - 部分帧处理
  - 动态 Caps 生成
end note

@enduml
```

### 设计特点

1. **三层架构**：GStreamer C 层 → C++ 实现层 → 格式读取层
2. **工厂模式**：FormatFactory 管理所有格式读取器的注册和创建
3. **属性系统**：统一使用 MSF Property System 进行属性管理
4. **自动注册**：通过宏系统自动生成 GStreamer 元素并注册
5. **类型安全**：使用 C++ 智能指针和强类型接口

## 类职责详细说明

### 1. GStreamer C 层（CDG00Src 等）

**自动生成**：通过 `DEFINE_GST_FORMAT_ELEMENT_WITH_PROPERTIES` 宏自动生成

**职责：**
- 实现 GstPushSrc 接口
- 管理 GStreamer 生命周期
- 桥接 GObject 属性到 C++ Property 系统
- 代理所有实际功能到 BinSrcImpl

**关键特性：**
- 使用 `G_ADD_PRIVATE` 机制持有私有数据
- 自动安装属性（从 IFormatReader::GetPropertyDefinitions()）
- 属性 set/get 自动桥接到 Reader
- 支持 `location` 基础属性和格式特定属性

**示例元素：**
```cpp
// CDG00Src 元素定义
DEFINE_GST_FORMAT_ELEMENT_WITH_PROPERTIES(
    msf::CDG00Reader,                  // ReaderClass
    "cdg00",                           // TypeName
    CDG00Src,                          // ElementClassName
    CDG00Src,                          // element_name
    CDG00_SRC,                         // ELEMENT_NAME
    "CDG0.0 Source",                   // LongName
    "Source/Video/File",               // Classification
    "Read CDG0.0 format remote sensing data files", // Description
    "MSF Project"                      // Author
);
```

### 2. BinSrcImpl (C++ 实现层)

**职责：**
- 持有 IFormatReader 智能指针
- 管理文件操作（打开、关闭、seek、read）
- 实现数据读取和缓冲区管理
- 桥接 Reader 和 GStreamer 层
- 管理 Caps 缓存

**核心成员：**
```cpp
std::unique_ptr<IFormatReader> reader_;  // 格式读取器
std::string location_;                    // 文件路径
FILE* file_;                             // 文件句柄
gsize file_size_;                        // 文件大小
gint64 current_offset_;                  // 当前读取偏移
bool is_eos_;                            // 是否到达文件末尾
GstCaps* cached_caps_;                   // 缓存的 caps
guint64 frame_number_;                   // 帧编号
```

**核心方法：**

**SetLocation(location)**
- 设置文件路径
- 必须在 Start() 之前调用

**Start()**
- 打开文件
- 读取并跳过文件头（如果有）
- 调用 Reader::Initialize()
- 重置内部状态

**Create(buffer)**
```cpp
GstFlowReturn Create(GstBuffer** buffer) {
    // 1. 获取 reader 的 block_size 和 stride_offset
    gsize block_size = reader_->GetBlockSize();
    gint64 stride_offset = reader_->GetStrideOffset();
    
    // 2. Seek 到当前位置并读取数据
    fseek(file_, current_offset_, SEEK_SET);
    fread(temp_data.data(), 1, block_size, file_);
    
    // 3. 调用 reader 处理数据
    GstCaps* caps = GetCaps();
    *buffer = reader_->ProcessFrame(temp_data.data(), bytes_read, caps);
    
    // 4. 更新偏移和帧号
    current_offset_ += stride_offset;
    frame_number_++;
    
    return GST_FLOW_OK;
}
```

**GetCaps()**
```cpp
GstCaps* GetCaps() {
    if (cached_caps_) {
        return gst_caps_ref(cached_caps_);
    }
    
    // 让 reader 根据当前配置生成 caps
    cached_caps_ = reader_->GetCaps();
    return gst_caps_ref(cached_caps_);
}
```

### 3. IFormatReader (抽象接口)

**职责：**
- 定义格式读取器的标准接口
- 支持属性系统
- 提供格式特定的处理抽象
- 生成输出 Caps

**核心接口：**
```cpp
class IFormatReader {
public:
    // 生命周期
    virtual bool Initialize() = 0;
    virtual bool ReadHeader() = 0;
    virtual void Close() {}
    
    // 数据处理
    virtual GstBuffer* ProcessFrame(const guint8* data, gsize size, GstCaps* caps) = 0;
    
    // 格式参数
    virtual gsize GetBlockSize() const = 0;
    virtual gint64 GetStrideOffset() const = 0;
    virtual bool HasHeader() const { return false; }
    virtual gsize GetHeaderSize() const { return 0; }
    
    // Caps 生成（新增）
    virtual GstCaps* GetCaps() = 0;
    
    // 属性系统
    virtual PropertyDefinitions GetPropertyDefinitions() const = 0;
    virtual bool SetProperty(const std::string& name, const PropertyValue& value) = 0;
    virtual PropertyValue GetProperty(const std::string& name) const = 0;
};
```

**关键设计：**
- `GetCaps()` 允许 Reader 根据当前配置动态生成输出格式
- 属性变化时，Reader 可以通过 `RecalculateParameters()` 更新内部状态
- `ProcessFrame()` 负责格式转换和数据处理

### 4. CDG00Reader (具体实现)

**职责：**
- 实现 CDG0.0 格式的读取和解析
- 处理 10-bit 到 8-bit 转换
- 解析行头信息
- 支持可配置属性（通道、步长、图像高度）
- 生成对应的 GRAY8 格式 Caps

**格式常量：**
```cpp
static constexpr gsize  kLineHeaderSize    = 16;      // 行头大小
static constexpr gsize  kLineParamSize     = 32;      // 行参数大小
static constexpr gsize  kLineDataPadding   = 1280;    // 行数据填充
static constexpr guint  kDefaultImageWidth  = 4096;   // 默认图像宽度
static constexpr guint  kDefaultImageHeight = 4096;   // 默认图像高度
static constexpr guint  kPixelDepth        = 10;      // 像素深度（10-bit）
static constexpr gint64 kDefaultStrideLines = 32;     // 默认步长（行数）
```

**核心成员：**
```cpp
bool initialized_;                    // 是否已初始化
gsize block_size_;                    // 块大小（字节）
gint64 stride_offset_;                // 步长偏移（字节）
std::vector<guint8> conversion_buffer_; // 转换缓冲区

// 可配置属性
CDG00Channel channel_;                // 通道选择（P/B1/B2/B3/B4）
guint stride_lines_;                  // 步长行数
guint image_width_;                   // 图像宽度
guint image_height_;                  // 图像高度
```

**核心方法：**

**Initialize()**
```cpp
bool Initialize() {
    RecalculateParameters();
    initialized_ = true;
    return true;
}
```

**RecalculateParameters()**
```cpp
void RecalculateParameters() {
    // 计算单行大小
    const gsize line_video_size = image_width_ * kPixelDepth / 8;
    const gsize total_line_size = kLineHeaderSize + kLineParamSize + 
                                  line_video_size + kLineDataPadding;
    
    // 计算块大小和步长
    block_size_ = total_line_size * image_height_;
    stride_offset_ = stride_lines_ * total_line_size;
    
    // 预分配转换缓冲区
    conversion_buffer_.reserve(image_width_ * image_height_);
}
```

**GetCaps()** (新增)
```cpp
GstCaps* GetCaps() {
    // 根据当前配置生成 GRAY8 格式的 caps
    GstVideoInfo info;
    gst_video_info_init(&info);
    gst_video_info_set_format(&info, GST_VIDEO_FORMAT_GRAY8, 
                              image_width_, image_height_);
    
    GstCaps* caps = gst_video_info_to_caps(&info);
    
    // 移除 framerate 以允许下游协商
    GstStructure* s = gst_caps_get_structure(caps, 0);
    gst_structure_remove_field(s, "framerate");
    
    return caps;
}
```

**ProcessFrame()** (支持部分帧)
```cpp
GstBuffer* ProcessFrame(const guint8* data, gsize size, GstCaps* caps) {
    // 1. 检查至少有一行完整数据
    const gsize line_size = /* 计算 */;
    if (size < line_size) {
        return nullptr;
    }
    
    // 2. 允许处理不完整的最后一帧
    if (size < block_size_) {
        GST_INFO("Partial frame detected: got %zu, expected %zu", size, block_size_);
    }
    
    // 3. 处理所有可用的完整行
    GstBuffer* buffer = ProcessVideoDataChannelP(data, size, caps);
    
    return buffer;
}
```

**ProcessVideoDataChannelP()** (支持 Padding)
```cpp
GstBuffer* ProcessVideoDataChannelP(const guint8* data, gsize size, GstCaps* caps) {
    // 1. 逐行处理和转换
    for (guint line = 0; line < num_lines; ++line) {
        ParseLineHeader(current_line_ptr, &line_header);
        const guint8* video_data = current_line_ptr + kLineHeaderSize + kLineParamSize;
        Convert10bitTo8bit(video_data, line_video_size, ...);
        current_line_ptr += total_line_size;
    }
    
    // 2. 创建固定大小的 buffer（与 caps 一致）
    const gsize expected_size = image_width_ * image_height_;
    GstBuffer* buffer = gst_buffer_new_allocate(nullptr, expected_size, nullptr);
    
    // 3. 填充数据
    GstMapInfo map;
    gst_buffer_map(buffer, &map, GST_MAP_WRITE);
    memcpy(map.data, conversion_buffer_.data(), total_converted);
    
    // 4. 如果数据不足，用零填充（处理文件末尾不完整帧）
    if (total_converted < expected_size) {
        memset(map.data + total_converted, 0, expected_size - total_converted);
    }
    
    gst_buffer_unmap(buffer, &map);
    return buffer;
}
```

**Convert10bitTo8bit()**
```cpp
gsize Convert10bitTo8bit(const guint8* input_data, gsize input_size,
                         guint8* output_buffer, gsize output_size) {
    // 10-bit 数据打包：4 像素 = 5 字节
    const gsize pixels_per_pack = 4;
    const gsize bytes_per_pack = 5;
    
    for (gsize pack = 0; pack < num_packs; ++pack) {
        const guint8* pack_data = input_data + (pack * bytes_per_pack);
        
        // 提取 4 个 10-bit 像素
        const guint16 p0 = (pack_data[0] << 2) | (pack_data[1] >> 6);
        const guint16 p1 = ((pack_data[1] & 0x3F) << 4) | (pack_data[2] >> 4);
        const guint16 p2 = ((pack_data[2] & 0x0F) << 6) | (pack_data[3] >> 2);
        const guint16 p3 = ((pack_data[3] & 0x03) << 8) | pack_data[4];
        
        // 转换为 8-bit（取高 8 位）
        output_buffer[output_index++] = p0 >> 2;
        output_buffer[output_index++] = p1 >> 2;
        output_buffer[output_index++] = p2 >> 2;
        output_buffer[output_index++] = p3 >> 2;
    }
    
    return output_index;
}
```

### 5. FormatFactory (工厂类)

**职责：**
- 管理所有格式读取器的注册
- 提供线程安全的实例创建
- 支持自动注册机制
- 管理 GStreamer 元素信息
- 批量注册所有元素到 GStreamer 插件

**核心方法：**
```cpp
class FormatFactory {
public:
    static FormatFactory& GetInstance();
    
    // 类型注册
    void RegisterType(const std::string& name, ReaderCreatorFunc creator);
    void RegisterTypeWithElement(const std::string& name, 
                                 ReaderCreatorFunc creator,
                                 const GstBinSrcInfo& element_info);
    
    // 创建实例
    std::unique_ptr<IFormatReader> CreateReader(const std::string& type_name);
    
    // GStreamer 集成
    bool RegisterAllGstElements(GstPlugin* plugin);
    std::vector<GstBinSrcInfo> GetGstElementInfos() const;
    
    // 查询
    bool IsRegistered(const std::string& type_name) const;
    std::vector<std::string> GetRegisteredTypes() const;
    
private:
    std::mutex registry_mutex_;
    std::map<std::string, ReaderCreatorFunc> registered_types_;
    std::map<std::string, GstBinSrcInfo> gst_element_infos_;
};
```

## 数据流程

### 完整数据流程图

```plantuml
@startuml
!theme aws-orange

participant "GStreamer\nPipeline" as GST
participant "CDG00Src\n(C Layer)" as Src
participant BinSrcImpl
participant IFormatReader
participant CDG00Reader

== 初始化阶段 ==

GST -> Src: 设置属性\nset_property("location", ...)
Src -> BinSrcImpl: SetLocation(path)
BinSrcImpl --> Src: true

GST -> Src: 设置属性\nset_property("image-height", 1024)
Src -> IFormatReader: SetProperty("image-height", 1024)
IFormatReader -> CDG00Reader: SetProperty(...)
CDG00Reader -> CDG00Reader: RecalculateParameters()
note right
  更新 block_size_ 和 stride_offset_
  基于新的 image_height_
end note
CDG00Reader --> IFormatReader: true

== 启动阶段 ==

GST -> Src: start()
Src -> BinSrcImpl: Start()
BinSrcImpl -> BinSrcImpl: OpenFile()
BinSrcImpl -> IFormatReader: Initialize()
IFormatReader -> CDG00Reader: Initialize()
CDG00Reader -> CDG00Reader: RecalculateParameters()
CDG00Reader --> IFormatReader: true
IFormatReader --> BinSrcImpl: true
BinSrcImpl --> Src: TRUE

== Caps 协商阶段 ==

GST -> Src: get_caps()
Src -> BinSrcImpl: GetCaps()
BinSrcImpl -> IFormatReader: GetCaps()
IFormatReader -> CDG00Reader: GetCaps()
CDG00Reader -> CDG00Reader: 生成 GRAY8 caps\n(width=4096, height=1024)
CDG00Reader --> IFormatReader: GstCaps*
IFormatReader --> BinSrcImpl: GstCaps* (缓存)
BinSrcImpl --> Src: GstCaps*
Src --> GST: GstCaps*

== 数据处理阶段 ==

loop 每一帧
    GST -> Src: create(buffer)
    Src -> BinSrcImpl: Create(buffer)
    
    BinSrcImpl -> IFormatReader: GetBlockSize()
    IFormatReader -> CDG00Reader: GetBlockSize()
    CDG00Reader --> IFormatReader: block_size_
    IFormatReader --> BinSrcImpl: block_size_
    
    BinSrcImpl -> IFormatReader: GetStrideOffset()
    IFormatReader -> CDG00Reader: GetStrideOffset()
    CDG00Reader --> IFormatReader: stride_offset_
    IFormatReader --> BinSrcImpl: stride_offset_
    
    BinSrcImpl -> BinSrcImpl: fseek(current_offset_)
    BinSrcImpl -> BinSrcImpl: fread(block_size_)
    
    BinSrcImpl -> BinSrcImpl: GetCaps()
    
    BinSrcImpl -> IFormatReader: ProcessFrame(data, size, caps)
    IFormatReader -> CDG00Reader: ProcessFrame(...)
    
    CDG00Reader -> CDG00Reader: 检查数据大小\n(允许部分帧)
    CDG00Reader -> CDG00Reader: ProcessVideoDataChannelP()
    
    loop 逐行处理
        CDG00Reader -> CDG00Reader: ParseLineHeader()
        CDG00Reader -> CDG00Reader: Convert10bitTo8bit()
    end
    
    CDG00Reader -> CDG00Reader: 创建固定大小 buffer\n(与 caps 一致)
    CDG00Reader -> CDG00Reader: 填充数据 + padding\n(如果需要)
    
    CDG00Reader --> IFormatReader: GstBuffer*
    IFormatReader --> BinSrcImpl: GstBuffer*
    
    BinSrcImpl -> BinSrcImpl: 更新 offset += stride_offset_
    BinSrcImpl -> BinSrcImpl: frame_number_++
    
    BinSrcImpl --> Src: GST_FLOW_OK
    Src --> GST: GST_FLOW_OK
end

== 结束阶段 ==

GST -> Src: stop()
Src -> BinSrcImpl: Stop()
BinSrcImpl -> BinSrcImpl: CloseFile()
BinSrcImpl -> IFormatReader: Close()
IFormatReader -> CDG00Reader: Close()
CDG00Reader --> IFormatReader: void
IFormatReader --> BinSrcImpl: void
BinSrcImpl --> Src: TRUE

@enduml
```

### 关键流程说明

1. **属性设置时机**：
   - 在 `start()` 之前设置
   - CDG00Reader 的 `SetProperty()` 会调用 `RecalculateParameters()` 立即更新内部状态

2. **Caps 生成流程**：
   - GStreamer 调用 `get_caps()` 进行协商
   - BinSrcImpl 调用 `reader_->GetCaps()`
   - CDG00Reader 根据当前的 `image_width_` 和 `image_height_` 动态生成 caps
   - Caps 被缓存在 BinSrcImpl 中

3. **数据读取流程**：
   - BinSrcImpl 使用 `GetBlockSize()` 确定读取大小
   - 使用 `GetStrideOffset()` 更新下一次读取位置
   - 读取的数据传递给 Reader 的 `ProcessFrame()`

4. **部分帧处理**：
   - 当文件末尾数据不足 `block_size_` 时，仍然处理可用的完整行
   - 输出 buffer 使用零填充到期望大小（与 caps 一致）
   - 确保下游元素收到正确大小的 buffer

## 属性系统支持

### 属性定义和注册

CDG00Reader 通过 MSF Property System 定义可配置属性：

```cpp
PropertyDefinitions CDG00Reader::GetPropertyDefinitions() const {
    PropertyDefinitions defs;
    
    // Channel 属性
    PropertyDefinition channel_def;
    channel_def.name = "channel";
    channel_def.type = PROPERTY_TYPE_INTEGER;
    channel_def.default_value = PropertyValue(static_cast<int>(CHANNEL_P));
    channel_def.description = "Channel selection (0=P, 1=B1, 2=B2, 3=B3, 4=B4)";
    channel_def.min_value = PropertyValue(static_cast<int>(CHANNEL_P));
    channel_def.max_value = PropertyValue(static_cast<int>(CHANNEL_B4));
    defs.push_back(channel_def);
    
    // Stride lines 属性
    PropertyDefinition stride_def;
    stride_def.name = "stride-lines";
    stride_def.type = PROPERTY_TYPE_INTEGER;
    stride_def.default_value = PropertyValue(static_cast<int>(kDefaultStrideLines));
    stride_def.description = "Number of lines to stride per read";
    stride_def.min_value = PropertyValue(1);
    stride_def.max_value = PropertyValue(1024);
    defs.push_back(stride_def);
    
    // Image height 属性
    PropertyDefinition height_def;
    height_def.name = "image-height";
    height_def.type = PROPERTY_TYPE_INTEGER;
    height_def.default_value = PropertyValue(static_cast<int>(kDefaultImageHeight));
    height_def.description = "Height of the image to read";
    height_def.min_value = PropertyValue(1);
    height_def.max_value = PropertyValue(16384);
    defs.push_back(height_def);
    
    return defs;
}
```

### 属性设置和验证

```cpp
bool CDG00Reader::SetProperty(const std::string& name, const PropertyValue& value) {
    if (name == "channel") {
        int channel_val = value.Get<int>();
        if (channel_val < CHANNEL_P || channel_val > CHANNEL_B4) {
            GST_WARNING("Invalid channel value: %d", channel_val);
            return false;
        }
        channel_ = static_cast<CDG00Channel>(channel_val);
        return true;
    }
    else if (name == "stride-lines") {
        int stride_val = value.Get<int>();
        if (stride_val < 1 || stride_val > 1024) {
            GST_WARNING("Invalid stride-lines value: %d", stride_val);
            return false;
        }
        stride_lines_ = static_cast<guint>(stride_val);
        RecalculateParameters();  // 立即重新计算
        return true;
    }
    else if (name == "image-height") {
        int height_val = value.Get<int>();
        if (height_val < 1 || height_val > 16384) {
            GST_WARNING("Invalid image-height value: %d", height_val);
            return false;
        }
        image_height_ = static_cast<guint>(height_val);
        RecalculateParameters();  // 立即重新计算
        return true;
    }
    
    return false;
}
```

### 自动桥接到 GStreamer

宏 `DEFINE_GST_FORMAT_ELEMENT_WITH_PROPERTIES` 会自动：

1. **在 class_init 中安装属性**：
```cpp
// 自动从 Reader 获取属性定义
auto temp_reader = std::make_unique<ReaderClass>();
PropertyDefinitions definitions = temp_reader->GetPropertyDefinitions();

// 为每个属性创建 GParamSpec 并安装
for (const auto& def : definitions) {
    GParamSpec* pspec = CreateGParamSpecFromDefinition(def);
    g_object_class_install_property(gobject_class, prop_id++, pspec);
}
```

2. **在 set_property 中桥接**：
```cpp
static void element_name_set_property(GObject* object, guint prop_id, 
                                     const GValue* value, GParamSpec* pspec) {
    // 获取 reader
    auto* reader = dynamic_cast<ReaderClass*>(priv->impl->GetReader());
    
    // 转换 GValue 到 PropertyValue
    PropertyValue prop_value = ConvertGValueToPropertyValue(value, prop_type);
    
    // 调用 reader 的 SetProperty
    reader->SetProperty(g_param_spec_get_name(pspec), prop_value);
}
```

3. **在 get_property 中桥接**：
```cpp
static void element_name_get_property(GObject* object, guint prop_id,
                                     GValue* value, GParamSpec* pspec) {
    auto* reader = dynamic_cast<ReaderClass*>(priv->impl->GetReader());
    
    // 从 reader 获取属性值
    PropertyValue prop_value = reader->GetProperty(g_param_spec_get_name(pspec));
    
    // 转换 PropertyValue 到 GValue
    ConvertPropertyValueToGValue(prop_value, value);
}
```

### 使用示例

```bash
# 使用默认参数
gst-launch-1.0 CDG00Src location=data.dat ! ...

# 自定义 image-height 和 stride-lines
gst-launch-1.0 \
    CDG00Src location=data.dat image-height=1024 stride-lines=32 ! \
    videoconvert ! \
    autovideosink

# 查看所有属性
gst-inspect-1.0 CDG00Src
```

## CDG00Reader 功能点总结

### 支持的通道

```cpp
enum CDG00Channel {
    CHANNEL_P = 0,   // 全色谱
    CHANNEL_B1 = 1,  // B1 谱段
    CHANNEL_B2 = 2,  // B2 谱段
    CHANNEL_B3 = 3,  // B3 谱段
    CHANNEL_B4 = 4   // B4 谱段
};
```

### 格式规格

- **行结构**：`[Header(16) + Param(32) + VideoData(5120) + Padding(1280)] = 6448 bytes`
- **像素格式**：10-bit packed → 8-bit GRAY8
- **打包方式**：4 像素 = 5 字节
- **默认尺寸**：4096 × 4096（可配置高度）
- **默认步长**：32 行（可配置）

### 核心功能

1. **参数计算**：
   - `block_size = total_line_size × image_height`
   - `stride_offset = total_line_size × stride_lines`
   - 支持属性变化时动态重新计算

2. **数据转换**：
   - 10-bit 到 8-bit：取高 8 位（右移 2 位）
   - 逐行处理，避免大内存分配
   - 使用预分配的转换缓冲区

3. **行头解析**：
   - 5 字节魔数
   - 3 字节行 ID
   - 包索引（行 ID 低 4 位）
   - 帧起始标记（package_index == 0）

4. **部分帧处理**（新增）：
   - 检测并处理文件末尾不完整的帧
   - 使用零填充确保输出 buffer 大小与 caps 一致
   - 日志记录部分帧信息

5. **动态 Caps 生成**（新增）：
   - 根据 `image_width_` 和 `image_height_` 生成 GRAY8 格式 caps
   - 支持属性变化后生成新的 caps
   - 移除 framerate 字段以允许灵活的帧率协商

### 可配置属性

| 属性名 | 类型 | 默认值 | 范围 | 说明 |
|--------|------|--------|------|------|
| `channel` | int | 0 (CHANNEL_P) | 0-4 | 通道选择 |
| `stride-lines` | int | 32 | 1-1024 | 每次读取的步长（行数） |
| `image-height` | int | 4096 | 1-16384 | 图像高度 |

*注：`image_width` 目前固定为 4096，未来可扩展为可配置属性*

## 扩展新格式

要添加新的格式支持（如 CDG0.1），只需：

1. **创建 Reader 类**：
```cpp
class CDG01Reader : public IFormatReader {
    // 实现所有虚方法
    bool Initialize() override;
    GstBuffer* ProcessFrame(...) override;
    GstCaps* GetCaps() override;
    PropertyDefinitions GetPropertyDefinitions() const override;
    // ...
};
```

2. **使用宏注册**：
```cpp
DEFINE_GST_FORMAT_ELEMENT_WITH_PROPERTIES(
    msf::CDG01Reader,
    "cdg01",
    CDG01Src,
    // ... 其他参数
);
```

3. **编译并使用**：
```bash
ninja -C builddir install
gst-launch-1.0 CDG01Src location=data.dat ! ...
```

## 总结

BinFileSrc 系统通过以下设计实现了高质量的代码架构：

1. **清晰的职责分离**：C 层、C++ 实现层、格式读取层各司其职
2. **统一的工厂模式**：FormatFactory 管理所有格式的注册和创建
3. **完善的属性系统**：使用 MSF Property System 进行统一管理
4. **类型安全**：使用 C++ 智能指针和强类型接口
5. **易于扩展**：新增格式只需实现接口并注册
6. **动态 Caps 生成**：Reader 根据配置动态生成输出格式
7. **健壮的错误处理**：支持部分帧处理和数据填充

该架构为 MSF 项目处理多种遥感数据格式提供了坚实的基础。
