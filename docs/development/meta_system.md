# Meta 系统架构设计

MSF Meta 系统提供了一套完整的元数据管理机制，采用工厂模式实现 C++ 元数据类型与 GStreamer meta 系统的无缝集成。

## 1. 为什么需要重构 Meta 系统？

### 1.1 当前问题

在现有架构中存在以下问题：

1. **类型混淆**：C++ 类 `RsImageMeta`（在 `algorithm_processor.hpp`）与 C 结构体 `_RsImageMeta`（在 `msf_meta_base.h`）命名相同但用途不同
2. **强耦合**：`IAlgorithmProcessor::UpdateMeta(RsImageMeta&)` 方法将 meta 更新逻辑耦合到处理器接口中
3. **使用复杂**：开发者需要手动编写 GStreamer meta 注册代码，流程繁琐
4. **扩展困难**：添加新的 meta 类型需要修改多处代码

```plantuml
@startuml 当前架构问题
!theme aws-orange

package "当前架构问题" {
    class IAlgorithmProcessor {
        + ProcessFrame()
        + UpdateMeta(RsImageMeta&)
    }
    
    class RsImageMeta {
        + width: uint32_t
        + height: uint32_t
        + ...
    }
    
    class AlgorithmElementImpl {
        + transform_frame()
        + create_metadata_from_frame()
    }
    
    class "_RsImageMeta\n(C struct)" as CStruct #FFE6E6 {
        + geo_info
        + image_info
        + sensor_info
    }
    
    IAlgorithmProcessor --> RsImageMeta : 强耦合
    AlgorithmElementImpl ..> RsImageMeta : 创建
    AlgorithmElementImpl ..> IAlgorithmProcessor : 调用 UpdateMeta
    RsImageMeta .. CStruct : 名称混淆
    
    note right of IAlgorithmProcessor
        问题：meta 更新逻辑
        耦合在处理器接口中
    end note
    
    note left of CStruct
        问题：C++ 类和 C 结构体
        名称相同，容易混淆
    end note
}

@enduml
```

### 1.2 重构目标

新的 Meta 系统将实现：

- **解耦设计**：meta 系统与 `IAlgorithmProcessor` 完全解耦
- **工厂模式**：类似 `AlgorithmFactory`，提供统一的注册和管理机制
- **简化使用**：开发者只需定义 C++ meta 类，自动完成 GStreamer 注册
- **灵活扩展**：轻松添加新的 meta 类型，无需修改框架代码

## 2. 系统架构设计

### 2.1 整体架构

```plantuml
@startuml Meta系统整体架构
!theme aws-orange

package "MSF Meta 系统" {
    
    package "C++ 层" {
        abstract class IMsfMeta {
            + {abstract} GetMetaType(): string
            + {abstract} SerializeToGst(): void*
            + {abstract} DeserializeFromGst(): bool
        }
        
        class RsImageMetaImpl {
            + width: uint32_t
            + height: uint32_t
            + geo_transform: array<double,6>
            + projection: string
            --
            + GetMetaType(): string
            + SerializeToGst(): void*
            + DeserializeFromGst(): bool
        }
        
        class DetectionMetaImpl {
            + detected_objects: size_t
            + confidence_threshold: float
            + objects: vector<Detection>
            --
            + GetMetaType(): string
            + SerializeToGst(): void*
            + DeserializeFromGst(): bool
        }
        
        class TrackingMetaImpl {
            + tracked_count: size_t
            + tracks: vector<Track>
            --
            + GetMetaType(): string
            + SerializeToGst(): void*
            + DeserializeFromGst(): bool
        }
        
        class MetaFactory <<singleton>> {
            - registered_types_: map
            - gst_meta_infos_: map
            --
            + {static} GetInstance(): MetaFactory&
            + RegisterMeta<T>(): void
            + AddMetaToBuffer<T>(): bool
            + GetMetaFromBuffer<T>(): optional<T>
            + RemoveMetaFromBuffer<T>(): bool
        }
        
        class MetaRegistrar<T> {
            + MetaRegistrar(name)
        }
        
        IMsfMeta <|-- RsImageMetaImpl
        IMsfMeta <|-- DetectionMetaImpl
        IMsfMeta <|-- TrackingMetaImpl
        MetaFactory o-- IMsfMeta : 管理
        MetaRegistrar ..> MetaFactory : 注册
    }
    
    package "GStreamer 层" {
        struct MsfGenericMeta {
            + meta: GstMeta
            + data: gpointer
            + data_size: gsize
        }
        
        note right of MsfGenericMeta
            统一结构：所有 meta 类型
            都使用同一个 C 结构体
        end note
    }
    
    RsImageMetaImpl ..> MsfGenericMeta : 序列化为字节流
    DetectionMetaImpl ..> MsfGenericMeta : 序列化为字节流
    TrackingMetaImpl ..> MsfGenericMeta : 序列化为字节流
    
    package "使用层" {
        class IAlgorithmProcessor {
            + ProcessFrame()
            + SetInfo()
        }
        
        note right of IAlgorithmProcessor
            不再有 UpdateMeta 方法
            在 ProcessFrame 中直接
            操作 GstBuffer meta
        end note
    }
    
    IAlgorithmProcessor ..> MetaFactory : 使用
}

@enduml
```

### 2.2 核心组件说明

#### 2.2.1 IMsfMeta 接口

C++ meta 抽象基类，所有自定义 meta 必须继承此接口：

```cpp
namespace msf {

class IMsfMeta {
public:
    virtual ~IMsfMeta() = default;
    
    /**
     * @brief 获取 meta 类型名称（用于注册和查找）
     */
    virtual std::string GetMetaType() const = 0;
    
    /**
     * @brief 序列化：将 C++ 对象序列化为字节流
     * @param out_size [out] 序列化后的数据大小
     * @return 新分配的内存指针（使用 g_malloc 分配，需要调用 Release 释放）
     * @note 返回 nullptr 表示序列化失败
     */
    virtual void* Serialize(size_t& out_size) const = 0;
    
    /**
     * @brief 反序列化：从字节流恢复 C++ 对象
     * @param data 序列化的数据指针
     * @param size 数据大小
     * @return true 成功，false 失败
     */
    virtual bool Deserialize(const void* data, size_t size) = 0;
    
    /**
     * @brief 释放 Serialize 分配的内存
     * @param data Serialize 返回的指针
     * @note 默认使用 g_free，如果使用其他分配器请重写此方法
     */
    virtual void Release(void* data) const {
        g_free(data);
    }
};

} // namespace msf
```

**设计要点**：

- **Serialize**：将 C++ 对象序列化为字节流，内存管理由 C++ 层负责
- **Deserialize**：从字节流恢复 C++ 对象，无需关心 GStreamer 内部结构
- **Release**：提供默认实现（g_free），可重写以支持自定义内存分配器
- **职责分离**：C 层只存储 `gpointer + size`，所有逻辑在 C++ 层

#### 2.2.2 MetaFactory 工厂类

单例模式的工厂类，提供线程安全的静态方法管理 meta 类型：

```cpp
namespace msf {

class MetaFactory {
public:
    /**
     * @brief 添加 meta 到 GstBuffer（静态方法，线程安全）
     * @param buffer 目标 buffer
     * @param meta C++ meta 对象
     * @return true 成功，false 失败
     */
    template<typename MetaType>
    static bool AddMetaToBuffer(GstBuffer* buffer, const MetaType& meta);
    
    /**
     * @brief 从 GstBuffer 获取 meta（静态方法，线程安全）
     * @param buffer 源 buffer
     * @return std::optional<MetaType> 成功返回 meta 对象，失败返回空
     */
    template<typename MetaType>
    static std::optional<MetaType> GetMetaFromBuffer(GstBuffer* buffer);
    
    /**
     * @brief 注册 meta 类型（线程安全）
     * @param meta_name Meta 类型名称
     * @param meta_info GStreamer meta info
     */
    template<typename MetaType>
    static void RegisterMeta(const std::string& meta_name, 
                            const GstMetaInfo* meta_info);
    
    /**
     * @brief 获取单例实例（线程安全）
     * 使用 C++11 magic static 保证线程安全的懒初始化
     */
    static MetaFactory& GetInstance();

private:
    MetaFactory() = default;
    ~MetaFactory() = default;
    
    // 禁止拷贝和移动
    MetaFactory(const MetaFactory&) = delete;
    MetaFactory& operator=(const MetaFactory&) = delete;
    MetaFactory(MetaFactory&&) = delete;
    MetaFactory& operator=(MetaFactory&&) = delete;
    
    // 获取 meta info（内部静态方法，线程安全）
    template<typename MetaType>
    static const GstMetaInfo* GetMetaInfoStatic();
    
    // 线程安全的注册表
    std::mutex registry_mutex_;
    std::map<std::type_index, const GstMetaInfo*> meta_info_map_;
    std::map<std::string, const GstMetaInfo*> meta_name_map_;
};

} // namespace msf
```

**线程安全设计**：

1. **C++11 Magic Static**：`GetInstance()` 使用静态局部变量，C++11 保证线程安全初始化
2. **静态方法**：`AddMetaToBuffer/GetMetaFromBuffer` 为静态方法，避免频繁获取单例
3. **读写保护**：注册表访问使用 `std::mutex` 保护，可选用 `std::shared_mutex` 优化读性能
4. **无竞争风险**：GStreamer 多线程管道环境下完全安全

#### 2.2.3 统一的 GStreamer Meta 结构体

所有自定义 meta 都使用同一个极简结构体：

```c
/* 通用的 MSF Meta 结构体（所有自定义 meta 都使用此结构） */
typedef struct _MsfGenericMeta MsfGenericMeta;

struct _MsfGenericMeta {
    GstMeta meta;           /* GStreamer 标准 meta 头（必须是第一个字段） */
    gpointer data;          /* 序列化后的数据指针 */
    gsize data_size;        /* 数据大小 */
};
```

**设计要点**：

- **极简设计**：只包含 `GstMeta` 头 + 数据指针 + 大小
- **统一结构**：所有 meta 类型共用同一个 C 结构体
- **内存管理**：数据指针由 C++ 层的 `Serialize/Release` 管理

#### 2.2.4 自动注册宏

`DEFINE_MSF_META` 宏自动生成所有 C 层代码和注册逻辑：

```cpp
/**
 * @brief 定义并注册 MSF Meta 类型
 * @param CppMetaClass C++ Meta 类名（必须继承 IMsfMeta）
 * @param meta_name C 函数前缀（小写，如 detection_meta）
 * @param META_NAME 宏前缀（大写，如 DETECTION_META）
 * 
 * @example
 * DEFINE_MSF_META(msf::DetectionMetaImpl, detection_meta, DETECTION_META)
 */
#define DEFINE_MSF_META(CppMetaClass, meta_name, META_NAME) \
    /* C 层：GStreamer Meta API 和实现 */ \
    /* 自动生成 init/free/transform 函数 */ \
    /* C++ 层：自动注册到 MetaFactory */
```

宏会自动生成：
1. GStreamer meta API 类型注册
2. meta 初始化函数（将 data 指针初始化为 NULL）
3. meta 释放函数（调用 g_free 释放数据）
4. meta transform 函数（深拷贝字节流）
5. 全局注册对象（将类型注册到 MetaFactory）

## 3. Meta 与其他模块的协作关系

### 3.1 Meta 与 IAlgorithmProcessor 的解耦

```plantuml
@startuml Meta与Processor解耦
!theme aws-orange

participant "YOLOv8Processor" as yolo
participant "GstBuffer" as buffer
participant "MetaFactory" as factory
participant "DetectionMetaImpl" as meta

activate yolo
yolo -> yolo: ProcessFrame(in_frame, out_frame)
note right: 执行目标检测算法

yolo -> meta: 创建 meta 对象
activate meta
meta --> yolo: detection_meta
deactivate meta

yolo -> yolo: 填充检测结果
note right
    detection_meta.detected_objects = 5
    detection_meta.confidence = 0.85
    detection_meta.objects = [...]
end note

yolo -> factory: AddMetaToBuffer(out_frame.buffer, detection_meta)
activate factory

factory -> factory: 序列化 C++ 对象
factory -> buffer: gst_buffer_add_meta()
activate buffer
buffer --> factory: GstMeta*
deactivate buffer

factory --> yolo: true
deactivate factory

yolo --> yolo: return GST_FLOW_OK
deactivate yolo

note over factory
    关键设计：
    1. Processor 不再有 UpdateMeta 方法
    2. 直接通过 Factory 操作 GstBuffer
    3. Meta 创建和管理完全解耦
end note

@enduml
```

### 3.2 Meta 在处理链中的传递

```plantuml
@startuml Meta在处理链中传递
!theme aws-orange

participant "BinFileSrc" as src
participant "YOLOv8" as yolo
participant "DeepSort" as sort
participant "Sink" as sink
database "GstBuffer\n(meta池)" as buffer

activate src
src -> src: 读取图像
src -> buffer: 创建 GstBuffer
activate buffer

src -> buffer: 添加 RsImageMeta
note right: 添加源图像元数据

src -> yolo: 推送 buffer
deactivate src

activate yolo
yolo -> buffer: 读取 RsImageMeta (可选)
buffer --> yolo: image_meta

yolo -> yolo: 执行目标检测
yolo -> buffer: 添加 DetectionMeta
note right: 添加检测结果元数据

yolo -> sort: 推送 buffer
deactivate yolo

activate sort
sort -> buffer: 读取 DetectionMeta
buffer --> sort: detection_meta

sort -> sort: 执行目标跟踪
note right
    使用上游检测结果
    进行多目标跟踪
end note

sort -> buffer: 添加 TrackingMeta
note right: 添加跟踪结果元数据

sort -> sink: 推送 buffer
deactivate sort

activate sink
sink -> buffer: 读取所有 meta
buffer --> sink: [RsImageMeta,\nDetectionMeta,\nTrackingMeta]

sink -> sink: 保存结果和元数据
deactivate sink
deactivate buffer

note over buffer
    GstBuffer 作为 meta 载体
    在整个处理链中传递
    每个元素可以添加/读取 meta
end note

@enduml
```

### 3.3 Meta 与 GstBuffer 的协作

```plantuml
@startuml Meta与GstBuffer协作
!theme aws-orange

class GstBuffer {
    + pts: GstClockTime
    + dts: GstClockTime
    + duration: GstClockTime
    + data: GstMemory*
    --
    + gst_buffer_add_meta()
    + gst_buffer_get_meta()
    + gst_buffer_iterate_meta()
}

class GstMeta {
    + info: GstMetaInfo*
    + flags: GstMetaFlags
}

class MsfGenericMeta {
    + meta: GstMeta
    + data: gpointer
    + data_size: gsize
}

class MetaFactory {
    + AddMetaToBuffer<T>()
    + GetMetaFromBuffer<T>()
}

class "DetectionMetaImpl\n(C++)" as DetectionCpp {
    + detected_objects: size_t
    + Serialize(): void*
    + Deserialize(): bool
}

class "RsImageMetaImpl\n(C++)" as ImageCpp {
    + width: uint32_t
    + Serialize(): void*
    + Deserialize(): bool
}

GstBuffer "1" *-- "0..*" GstMeta : 包含
GstMeta <|-- MsfGenericMeta

MetaFactory ..> GstBuffer : 操作
MetaFactory ..> MsfGenericMeta : 序列化/反序列化
DetectionCpp ..> MsfGenericMeta : 序列化为
ImageCpp ..> MsfGenericMeta : 序列化为

note right of GstBuffer
    一个 GstBuffer 可以包含
    多个不同类型的 meta
end note

note left of MetaFactory
    Factory 负责：
    1. C++ 对象序列化为字节流
    2. 字节流存储在 MsfGenericMeta
    3. 从字节流反序列化为 C++ 对象
    4. 类型安全的 meta 操作
end note

note bottom of MsfGenericMeta
    统一结构：所有 meta 类型
    都使用同一个 C 结构体
    只存储序列化后的字节流
end note

@enduml
```

## 4. 运行时序图

### 4.1 Meta 注册时序

```plantuml
@startuml Meta注册时序
!theme aws-orange

participant "Plugin Init" as init
participant "MetaRegistrar<T>" as registrar
participant "MetaFactory" as factory
participant "GStreamer" as gst

activate init
init -> registrar: 全局对象构造
activate registrar

registrar -> factory: GetInstance()
activate factory
factory --> registrar: factory 实例
deactivate factory

registrar -> factory: RegisterMeta<RsImageMetaImpl>(\n  "rs_image_meta",\n  rs_image_meta_get_info())
activate factory

factory -> gst: 调用 GStreamer API\n注册 meta 类型
activate gst
gst --> factory: GType
deactivate gst

factory -> factory: 保存 meta_info\n和创建函数
factory --> registrar: 注册成功
deactivate factory

registrar --> init: 注册完成
deactivate registrar

init -> init: 继续初始化其他 meta
deactivate init

note right of registrar
    自动注册：
    DEFINE_MSF_META 宏
    生成全局 MetaRegistrar
    对象，在 plugin_init 前
    自动完成注册
end note

@enduml
```

### 4.2 Meta 创建和添加时序

```plantuml
@startuml Meta创建和添加时序
!theme aws-orange

participant "Processor" as proc
participant "MetaImpl\n(C++ 对象)" as cpp_meta
participant "MetaFactory" as factory
participant "GstBuffer" as buffer
participant "GstMeta\n(C 结构体)" as gst_meta

activate proc
proc -> proc: ProcessFrame(in, out)

proc -> cpp_meta: 创建 C++ meta 对象
activate cpp_meta
cpp_meta --> proc: detection_meta
deactivate cpp_meta

proc -> proc: 填充 meta 数据
note right
    detection_meta.detected_objects = 5
    detection_meta.confidence = 0.85
end note

proc -> factory: AddMetaToBuffer(buffer, detection_meta)
activate factory

factory -> cpp_meta: Serialize(out_size)
activate cpp_meta
cpp_meta -> cpp_meta: 序列化为字节流\n(使用 g_malloc)
cpp_meta --> factory: data_ptr + size
deactivate cpp_meta

factory -> buffer: gst_buffer_add_meta(\n  buffer,\n  DETECTION_META_INFO,\n  NULL)
activate buffer
buffer -> gst_meta: 分配 MsfGenericMeta\n并初始化
activate gst_meta
gst_meta --> buffer: meta*
deactivate gst_meta

buffer --> factory: MsfGenericMeta*
deactivate buffer

factory -> gst_meta: 设置 data 和 data_size
activate gst_meta
deactivate gst_meta

factory --> proc: true
deactivate factory

proc --> proc: return GST_FLOW_OK
deactivate proc

note over factory
    序列化过程：
    1. C++ 对象 → GstMeta 结构体
    2. 处理字符串、容器等复杂类型
    3. 内存由 GStreamer 管理
end note

@enduml
```

### 4.3 Meta 读取和使用时序

```plantuml
@startuml Meta读取和使用时序
!theme aws-orange

participant "下游Processor" as proc
participant "MetaFactory" as factory
participant "GstBuffer" as buffer
participant "GstMeta" as gst_meta
participant "MetaImpl\n(C++ 对象)" as cpp_meta

activate proc
proc -> proc: ProcessFrame(in, out)

proc -> factory: GetMetaFromBuffer<DetectionMetaImpl>(in.buffer)
activate factory

factory -> buffer: gst_buffer_get_meta(\n  buffer,\n  DETECTION_META_API_TYPE)
activate buffer

buffer -> buffer: 遍历 meta 链表
buffer -> gst_meta: 查找匹配类型
activate gst_meta
gst_meta --> buffer: meta*
deactivate gst_meta

buffer --> factory: GstMeta*
deactivate buffer

alt meta 存在
    factory -> cpp_meta: 创建 C++ 对象
    activate cpp_meta
    cpp_meta --> factory: detection_meta
    deactivate cpp_meta
    
    factory -> gst_meta: 获取 data 和 data_size
    activate gst_meta
    gst_meta --> factory: data_ptr + size
    deactivate gst_meta
    
    factory -> cpp_meta: Deserialize(data, size)
    activate cpp_meta
    cpp_meta -> cpp_meta: 从字节流恢复数据
    cpp_meta --> factory: true
    deactivate cpp_meta
    
    factory --> proc: optional<DetectionMetaImpl>\n(有值)
else meta 不存在
    factory --> proc: optional<DetectionMetaImpl>\n(空)
end

deactivate factory

alt meta 存在
    proc -> proc: 使用检测结果
    note right
        for (auto& obj : detection_meta->objects) {
            tracker.Update(obj.bbox);
        }
    end note
else meta 不存在
    proc -> proc: 使用默认行为
    note right: 可能是第一帧或上游未提供检测结果
end

proc --> proc: return GST_FLOW_OK
deactivate proc

note over factory
    反序列化过程：
    1. GstMeta 结构体 → C++ 对象
    2. 恢复字符串、容器等复杂类型
    3. 使用 std::optional 处理不存在的情况
end note

@enduml
```

## 5. 实现示例

### 5.1 定义自定义 Meta 类型

**无需定义 C 层结构体！** 所有 meta 都使用统一的 `MsfGenericMeta` 结构体。

#### 5.1.1 C++ 层：Meta 实现类

在自定义头文件中（`detection_meta.hpp`）：

```cpp
#include "meta_factory.hpp"
#include <opencv2/opencv.hpp>
#include <vector>

namespace msf {

// 检测对象结构（POD 类型，可直接序列化）
struct Detection {
    cv::Rect2f bbox;
    float confidence;
    int class_id;
    char class_name[64];  // 固定大小，便于序列化
};

// C++ Meta 实现类
class DetectionMetaImpl : public IMsfMeta {
public:
    // Meta 数据
    size_t detected_objects = 0;
    float confidence_threshold = 0.5f;
    std::vector<Detection> objects;
    
    // IMsfMeta 接口实现
    std::string GetMetaType() const override {
        return "detection_meta";
    }
    
    /**
     * @brief 序列化为字节流
     */
    void* Serialize(size_t& out_size) const override {
        // 计算需要的大小
        out_size = sizeof(size_t) +              // detected_objects
                   sizeof(float) +               // confidence_threshold
                   sizeof(size_t) +              // objects.size()
                   objects.size() * sizeof(Detection);
        
        // 分配内存（使用 g_malloc）
        guint8* buffer = (guint8*)g_malloc(out_size);
        if (!buffer) return nullptr;
        
        guint8* ptr = buffer;
        
        // 序列化数据
        std::memcpy(ptr, &detected_objects, sizeof(size_t));
        ptr += sizeof(size_t);
        
        std::memcpy(ptr, &confidence_threshold, sizeof(float));
        ptr += sizeof(float);
        
        size_t obj_count = objects.size();
        std::memcpy(ptr, &obj_count, sizeof(size_t));
        ptr += sizeof(size_t);
        
        if (obj_count > 0) {
            std::memcpy(ptr, objects.data(), obj_count * sizeof(Detection));
        }
        
        return buffer;
    }
    
    /**
     * @brief 从字节流反序列化
     */
    bool Deserialize(const void* data, size_t size) override {
        if (!data || size == 0) return false;
        
        const guint8* ptr = (const guint8*)data;
        const guint8* end = ptr + size;
        
        // 反序列化数据
        if (ptr + sizeof(size_t) > end) return false;
        std::memcpy(&detected_objects, ptr, sizeof(size_t));
        ptr += sizeof(size_t);
        
        if (ptr + sizeof(float) > end) return false;
        std::memcpy(&confidence_threshold, ptr, sizeof(float));
        ptr += sizeof(float);
        
        size_t obj_count;
        if (ptr + sizeof(size_t) > end) return false;
        std::memcpy(&obj_count, ptr, sizeof(size_t));
        ptr += sizeof(size_t);
        
        if (obj_count > 0) {
            size_t expected_size = obj_count * sizeof(Detection);
            if (ptr + expected_size > end) return false;
            
            objects.resize(obj_count);
            std::memcpy(objects.data(), ptr, expected_size);
        }
        
        return true;
    }
    
    // 使用默认的 Release（g_free）
};

} // namespace msf
```

#### 5.1.2 自动注册

在实现文件中（`detection_meta.cpp`）：

```cpp
#include "detection_meta.hpp"

// 一行代码完成所有注册！
DEFINE_MSF_META(msf::DetectionMetaImpl, detection_meta, DETECTION_META)
```

### 5.2 在 Processor 中使用 Meta

#### 5.2.1 上游处理器 - 添加 Meta

```cpp
// YOLOv8Processor::ProcessFrame 实现
GstFlowReturn Yolov8Processor::ProcessFrame(
    GstVideoFrame& in_frame, 
    GstVideoFrame& out_frame) {
    
    // 1. 执行目标检测算法
    cv::Mat input_image = ConvertGstFrameToMat(in_frame);
    std::vector<Detection> detections = RunDetection(input_image);
    
    // 2. 绘制检测结果
    if (draw_detections_) {
        DrawDetectionResults(input_image, detections);
    }
    
    // 3. 转换回 GstFrame
    ConvertMatToGstFrame(input_image, out_frame);
    
    // 4. 创建 detection meta
    DetectionMetaImpl detection_meta;
    detection_meta.detected_objects = detections.size();
    detection_meta.confidence_threshold = conf_threshold_;
    detection_meta.objects = detections;
    
    // 5. 添加 meta 到输出 buffer
    bool success = MetaFactory::GetInstance().AddMetaToBuffer(
        out_frame.buffer, detection_meta);
    
    if (!success) {
        GST_WARNING("Failed to add detection meta to buffer");
    }
    
    // 更新统计信息
    detected_objects_ += detections.size();
    processed_frames_++;
    
    return GST_FLOW_OK;
}
```

#### 5.2.2 下游处理器 - 读取 Meta

```cpp
// DeepSortProcessor::ProcessFrame 实现
GstFlowReturn DeepsortProcessor::ProcessFrame(
    GstVideoFrame& in_frame,
    GstVideoFrame& out_frame) {
    
    // 1. 从输入 buffer 读取上游的检测结果 meta
    auto detection_meta = MetaFactory::GetInstance()
        .GetMetaFromBuffer<DetectionMetaImpl>(in_frame.buffer);
    
    std::vector<Detection> detections;
    
    if (detection_meta.has_value()) {
        // 使用上游的检测结果
        detections = detection_meta->objects;
        GST_DEBUG("Received %zu detections from upstream", detections.size());
    } else {
        // 上游未提供检测结果，使用默认行为或跳过
        GST_WARNING("No detection meta found in input buffer");
        // 可以选择自己执行检测或直接通过
    }
    
    // 2. 执行目标跟踪
    cv::Mat image = ConvertGstFrameToMat(in_frame);
    
    for (const auto& det : detections) {
        tracker_->Update(det.bbox, det.confidence, det.class_id);
    }
    
    // 3. 获取跟踪结果并绘制
    auto tracks = tracker_->GetActiveTracks();
    DrawTrackingResults(image, tracks);
    
    // 4. 转换回 GstFrame
    ConvertMatToGstFrame(image, out_frame);
    
    // 5. 创建 tracking meta
    TrackingMetaImpl tracking_meta;
    tracking_meta.tracked_count = tracks.size();
    tracking_meta.tracks = tracks;
    
    // 6. 添加 tracking meta 到输出 buffer
    MetaFactory::GetInstance().AddMetaToBuffer(
        out_frame.buffer, tracking_meta);
    
    return GST_FLOW_OK;
}
```

#### 5.2.3 Sink 元素 - 读取所有 Meta

```cpp
// 在 Sink 元素中读取和保存元数据
void MySink::SaveMetadata(GstBuffer* buffer) {
    // 读取图像元数据（静态方法，线程安全）
    auto image_meta = MetaFactory::GetMetaFromBuffer<RsImageMetaImpl>(buffer);
    
    // 读取检测结果
    auto detection_meta = MetaFactory::GetMetaFromBuffer<DetectionMetaImpl>(buffer);
    
    // 读取跟踪结果
    auto tracking_meta = MetaFactory::GetMetaFromBuffer<TrackingMetaImpl>(buffer);
    
    // 构建 JSON 输出
    json j;
    
    if (image_meta.has_value()) {
        j["image"] = {
            {"width", image_meta->width},
            {"height", image_meta->height},
            {"projection", image_meta->projection}
        };
    }
    
    if (detection_meta.has_value()) {
        j["detection"] = {
            {"count", detection_meta->detected_objects},
            {"threshold", detection_meta->confidence_threshold}
        };
        
        for (const auto& obj : detection_meta->objects) {
            j["detection"]["objects"].push_back({
                {"bbox", {obj.bbox.x, obj.bbox.y, 
                         obj.bbox.width, obj.bbox.height}},
                {"confidence", obj.confidence},
                {"class_id", obj.class_id},
                {"class_name", obj.class_name}
            });
        }
    }
    
    if (tracking_meta.has_value()) {
        j["tracking"] = {
            {"count", tracking_meta->tracked_count}
        };
    }
    
    // 保存到文件
    std::ofstream file("metadata.json");
    file << j.dump(2);
}
```

## 6. 迁移指南

### 6.1 需要迁移的文件列表

根据代码分析，以下文件需要迁移：

**核心接口：**
- `source/filter/algorithm_processor.hpp` - 移除 `UpdateMeta` 方法，移除 C++ `RsImageMeta` 类
- `source/filter/algorithm_element.hpp` - 移除 `create_metadata_from_frame` 方法
- `source/filter/algorithm_element.cpp` - 移除 meta 创建和更新逻辑

**Processor 实现（7 个文件）：**
- `source/filter/yolov8_mps_processor.hpp/cpp`
- `source/filter/deepsort_mps_processor.hpp/cpp`
- `source/filter/deepsort_lynxi_processor.hpp/cpp`
- `source/filter/yolox_lynxi_processor.hpp/cpp`
- `source/filter/classifier_lynxi_processor.hpp`
- `source/filter/image_filter_test_processor.hpp/cpp`

### 6.2 迁移步骤

#### 步骤 1：创建新的 Meta 系统

1. 创建 `source/public/meta_factory.hpp` 和 `meta_factory.cpp`
2. 扩展 `source/public/msf_meta.h` 和 `msf_meta.c`
3. 实现 `IMsfMeta` 接口和 `MetaFactory` 类

#### 步骤 2：重构 RsImageMeta

1. 在 `msf_meta.h` 中保留 C 结构体 `_RsImageMeta`
2. 创建 `RsImageMetaImpl` C++ 类实现 `IMsfMeta`
3. 使用 `DEFINE_MSF_META` 宏注册

#### 步骤 3：更新 IAlgorithmProcessor 接口

```cpp
// 旧接口
class IAlgorithmProcessor {
    virtual void UpdateMeta(RsImageMeta& meta) = 0;  // 移除此方法
};

// 新接口
class IAlgorithmProcessor {
    virtual GstFlowReturn ProcessFrame(GstVideoFrame& in_frame, 
                                      GstVideoFrame& out_frame) = 0;
    // 不再需要 UpdateMeta 方法
};
```

#### 步骤 4：更新所有 Processor 实现

对每个 processor：

1. 移除 `UpdateMeta` 方法实现
2. 在 `ProcessFrame` 中使用 `MetaFactory` 添加 meta
3. 如果需要读取上游 meta，使用 `MetaFactory::GetMetaFromBuffer`

#### 步骤 5：更新 AlgorithmElementImpl

```cpp
// 旧代码
GstFlowReturn AlgorithmElementImpl::transform_frame(...) {
    // ...
    if (add_metadata_) {
        RsImageMeta meta = create_metadata_from_frame(out_frame);
        processor_->UpdateMeta(meta);  // 移除
    }
}

// 新代码
GstFlowReturn AlgorithmElementImpl::transform_frame(...) {
    // ...
    // Processor 自己在 ProcessFrame 中添加 meta
    // 不再需要 AlgorithmElementImpl 参与
}
```

### 6.3 兼容性处理

为了平滑过渡，可以提供兼容层：

```cpp
// 在过渡期保留旧方法但标记为 deprecated
class IAlgorithmProcessor {
    [[deprecated("Use MetaFactory::AddMetaToBuffer in ProcessFrame instead")]]
    virtual void UpdateMeta(RsImageMeta& meta) {
        // 空实现或日志警告
    }
};
```

## 7. 优势总结

新的 Meta 系统相比旧系统的优势：

| 方面 | 旧系统 | 新系统 |
|------|--------|--------|
| **耦合度** | meta 更新耦合在 IAlgorithmProcessor 接口中 | 完全解耦，通过 Factory 管理 |
| **扩展性** | 添加新 meta 需要修改多处代码 | 使用宏定义，自动注册 |
| **类型安全** | C 和 C++ 类型混用，容易出错 | 明确的类型分离和转换 |
| **使用复杂度** | 需要理解 GStreamer meta API | 简单的 C++ 接口，Factory 封装细节 |
| **灵活性** | 只能在特定时机更新 meta | 任何时候都可以添加/读取 meta |
| **可维护性** | 代码分散在多个模块 | 集中在 Factory 管理 |
| **C 层代码** | 每个 meta 需要自定义 C 结构体 | 统一使用 MsfGenericMeta |
| **内存管理** | 在 C 层手动管理每个指针 | 在 C++ 层统一管理 |
| **线程安全** | 需要额外考虑 | 设计保证线程安全 |

## 8. 线程安全保证

新的 Meta 系统在 GStreamer 多线程管道环境下完全安全：

### 8.1 单例初始化（C++11 Magic Static）

```cpp
static MetaFactory& GetInstance() {
    static MetaFactory instance;  // C++11 保证线程安全初始化
    return instance;
}
```

- **编译器保证**：C++11 标准保证静态局部变量的线程安全初始化
- **无需手动锁**：编译器自动生成初始化保护代码
- **懒初始化**：只在首次调用时初始化，后续直接访问

### 8.2 注册表保护（Mutex）

```cpp
template<typename MetaType>
static void RegisterMeta(const std::string& meta_name, const GstMetaInfo* meta_info) {
    auto& instance = GetInstance();
    std::lock_guard<std::mutex> lock(instance.registry_mutex_);
    
    std::type_index type_id(typeid(MetaType));
    instance.meta_info_map_[type_id] = meta_info;
    instance.meta_name_map_[meta_name] = meta_info;
}
```

- **写操作加锁**：注册时使用 `std::lock_guard` 独占访问
- **读操作加锁**：查询时同样使用锁保护
- **可选优化**：使用 `std::shared_mutex` 实现读写锁，提升读性能

### 8.3 静态方法设计

```cpp
// 用户调用（简洁且线程安全）
MetaFactory::AddMetaToBuffer(buffer, detection_meta);
auto meta = MetaFactory::GetMetaFromBuffer<DetectionMetaImpl>(buffer);
```

- **静态方法**：避免频繁调用 `GetInstance()`
- **无共享状态**：序列化/反序列化在栈上进行
- **GStreamer 保证**：`gst_buffer_add_meta/get_meta` 本身线程安全

### 8.4 性能优化建议

对于读多写少的场景，可使用读写锁优化：

```cpp
#include <shared_mutex>

class MetaFactory {
private:
    mutable std::shared_mutex registry_mutex_;  // 读写锁
    
    // 读操作（共享锁）
    template<typename MetaType>
    static const GstMetaInfo* GetMetaInfoStatic() {
        auto& instance = GetInstance();
        std::shared_lock<std::shared_mutex> lock(instance.registry_mutex_);
        // ... 查询操作
    }
    
    // 写操作（独占锁）
    template<typename MetaType>
    static void RegisterMeta(...) {
        auto& instance = GetInstance();
        std::unique_lock<std::shared_mutex> lock(instance.registry_mutex_);
        // ... 注册操作
    }
};
```

## 9. 完整的 DEFINE_MSF_META 宏定义

```cpp
/**
 * @brief 定义并注册 MSF Meta 类型
 * @param CppMetaClass C++ Meta 类名（必须继承 IMsfMeta）
 * @param meta_name C 函数前缀（小写，如 detection_meta）
 * @param META_NAME 宏前缀（大写，如 DETECTION_META）
 */
#define DEFINE_MSF_META(CppMetaClass, meta_name, META_NAME) \
    \
    /* ========== C 层：GStreamer Meta API 类型 ========== */ \
    G_BEGIN_DECLS \
    \
    GType meta_name##_api_get_type(void); \
    const GstMetaInfo *meta_name##_get_info(void); \
    \
    #define META_NAME##_API_TYPE (meta_name##_api_get_type()) \
    #define META_NAME##_INFO (meta_name##_get_info()) \
    \
    G_END_DECLS \
    \
    /* ========== C 层：GStreamer Meta 实现 ========== */ \
    \
    /* API 类型注册 */ \
    GType meta_name##_api_get_type(void) { \
        static GType type = 0; \
        if (g_once_init_enter(&type)) { \
            static const gchar *tags[] = { "video", "meta", #meta_name, NULL }; \
            GType _type = gst_meta_api_type_register(#CppMetaClass "API", tags); \
            g_once_init_leave(&type, _type); \
        } \
        return type; \
    } \
    \
    /* Meta 初始化函数 */ \
    static gboolean meta_name##_init(GstMeta *meta, gpointer params, GstBuffer *buffer) { \
        MsfGenericMeta *m = (MsfGenericMeta *)meta; \
        m->data = NULL; \
        m->data_size = 0; \
        return TRUE; \
    } \
    \
    /* Meta 释放函数 */ \
    static void meta_name##_free(GstMeta *meta, GstBuffer *buffer) { \
        MsfGenericMeta *m = (MsfGenericMeta *)meta; \
        if (m->data) { \
            g_free(m->data); \
            m->data = NULL; \
        } \
    } \
    \
    /* Meta Transform 函数 */ \
    static gboolean meta_name##_transform(GstBuffer *transbuf, GstMeta *meta, \
                                          GstBuffer *buffer, GQuark type, gpointer data) { \
        MsfGenericMeta *src = (MsfGenericMeta *)meta; \
        MsfGenericMeta *dst = (MsfGenericMeta *)gst_buffer_add_meta( \
            transbuf, meta_name##_get_info(), NULL); \
        if (dst && src->data && src->data_size > 0) { \
            /* 深拷贝字节流 */ \
            dst->data = g_memdup2(src->data, src->data_size); \
            dst->data_size = src->data_size; \
        } \
        return dst != NULL; \
    } \
    \
    /* Meta Info 注册 */ \
    const GstMetaInfo *meta_name##_get_info(void) { \
        static const GstMetaInfo *meta_info = NULL; \
        if (g_once_init_enter(&meta_info)) { \
            const GstMetaInfo *mi = gst_meta_register( \
                META_NAME##_API_TYPE, \
                #CppMetaClass, \
                sizeof(MsfGenericMeta), \
                meta_name##_init, \
                meta_name##_free, \
                meta_name##_transform \
            ); \
            g_once_init_leave(&meta_info, mi); \
        } \
        return meta_info; \
    } \
    \
    /* ========== C++ 层：自动注册到 MetaFactory ========== */ \
    namespace { \
        struct MetaRegistrar_##meta_name { \
            MetaRegistrar_##meta_name() { \
                msf::MetaFactory::RegisterMeta<CppMetaClass>( \
                    #meta_name, meta_name##_get_info()); \
            } \
        }; \
        static MetaRegistrar_##meta_name meta_registrar_instance_##meta_name; \
    }
```

**宏自动生成的内容**：

1. ✅ GStreamer meta API 类型注册（`gst_meta_api_type_register`）
2. ✅ Meta 初始化函数（将 data 指针初始化为 NULL）
3. ✅ Meta 释放函数（调用 g_free 释放序列化数据）
4. ✅ Meta transform 函数（深拷贝字节流，支持 buffer 转换）
5. ✅ Meta info 注册（`gst_meta_register`）
6. ✅ 全局注册对象（在程序启动时自动注册到 MetaFactory）

**开发者只需**：
- 实现 C++ meta 类（继承 `IMsfMeta`）
- 调用一次宏 `DEFINE_MSF_META`
- 无需编写任何 C 层代码！

## 10. 参考资料

- [GStreamer Meta 系统文档](https://gstreamer.freedesktop.org/documentation/additional/design/meta.html)
- [AlgorithmFactory 实现](./algorithm-factory.md)
- [Property 系统设计](./property-system.md)
- [MSF 架构设计](../guide/architecture.md)

## 11. 后续工作

1. **性能优化**：优化序列化/反序列化性能，减少内存拷贝
2. **Meta 池化**：实现 meta 对象池，减少动态分配
3. **序列化格式**：支持更多序列化格式（如 Protocol Buffers）
4. **跨进程传递**：支持 meta 在不同进程间传递
5. **工具支持**：提供 meta 查看和调试工具

