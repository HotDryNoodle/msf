# 架构设计

本文档详细介绍 MSF 框架的整体架构设计和各个模块的实现细节。

## 整体架构

MSF 框架采用模块化、可扩展的架构设计，基于 GStreamer 的插件系统构建。

```plantuml
@startuml
!theme plain

package "MSF 框架" {
    [Source Elements] as src
    [Filter Elements] as filter
    [Sink Elements] as sink
    [MetaData System] as meta
    [Algorithm Factory] as factory
    [Property System] as property
}

package "GStreamer Core" {
    [GstElement] as gstelement
    [GstPipeline] as pipeline
    [GstBus] as bus
}

package "依赖库" {
    [OpenCV] as opencv
    [LibTorch] as torch
    [Eigen3] as eigen
}

src -down-> filter : 视频流
filter -down-> sink : 处理后的流
filter -right-> meta : 附加元数据
filter -down-> factory : 创建处理器
filter -down-> property : 配置参数

src -up-> gstelement : 继承
filter -up-> gstelement : 继承
sink -up-> gstelement : 继承

filter -down-> opencv : 使用
filter -down-> torch : 使用
filter -down-> eigen : 使用

pipeline --> src : 包含
pipeline --> filter : 包含
pipeline --> sink : 包含

@enduml
```

## Source Elements 架构

Source Elements 负责从各种数据源读取数据。

```plantuml
@startuml Source_Elements
!define GSTREAMER_COLOR #E6F3FF
!define MSF_COLOR #FFE6E6

package "GStreamer Core" GSTREAMER_COLOR {
  class GstPushSrc {
    +create()
    +start()
    +stop()
  }
  
  class GstBaseSrc {
    +negotiate()
    +query()
  }
  
  class GstElement {
    +change_state()
    +set_property()
    +get_property()
  }
}

package "MSF Source Elements" MSF_COLOR {
  abstract class RsRawSrc {
    #location: gchar*
    #caps: GstCaps*
    +parse_header()
  }
  
  class BinFileSrc {
    -file: FILE*
    -each_line_data_size: gint
    -frame_lines: gint
    -stride_line: gint
    -current_frame_start_line: gint64
    +create()
    +start()
    +stop()
  }
  
  class GeoTiffFileSrc {
    -tiff_handle: TIFF*
    -geo_tags: GeoTiffTags
    +read_geotiff()
    +extract_geo_info()
  }
  
  class DeviceSrc {
    -device_handle: void*
    -clock_source: GstClock*
    +init_device()
    +read_frame()
  }
  
  abstract class MetaDataSrc {
    #data_format: MetaFormat
    +parse_metadata()
  }
  
  class GnssDataSrc {
    -gnss_parser: GnssParser
    +read_gnss_data()
  }
  
  class StarSensorSrc {
    -sensor_handle: StarSensorHandle
    +read_sensor_data()
  }
}

GstElement <|-- GstBaseSrc
GstBaseSrc <|-- GstPushSrc
GstPushSrc <|-- RsRawSrc
RsRawSrc <|-- BinFileSrc
RsRawSrc <|-- GeoTiffFileSrc
RsRawSrc <|-- DeviceSrc
GstPushSrc <|-- MetaDataSrc
MetaDataSrc <|-- GnssDataSrc
MetaDataSrc <|-- StarSensorSrc

@enduml
```

### BinFileSrc 详解

`BinFileSrc` 是最常用的数据源，用于从文件系统读取遥感影像文件。

**主要特性：**
- 支持多种格式：GeoTIFF、ENVI、.img、国产卫星格式等
- 流式读取：支持大文件的逐帧读取
- 元数据解析：自动解析并附加地理信息
- 可配置参数：行数、列数、数据类型等

**关键实现：**
1. `parse_header()`: 解析文件头，提取影像参数
2. `create()`: 读取一帧数据并创建 GstBuffer
3. `start()/stop()`: 打开/关闭文件句柄

## Filter Elements 架构

Filter Elements 是框架的核心，负责各种影像处理和算法。

```plantuml
@startuml Filter_Elements
!define GSTREAMER_COLOR #E6F3FF
!define MSF_COLOR #FFE6E6

package "GStreamer Core" GSTREAMER_COLOR {
  class GstVideoFilter {
    +transform_frame()
    +set_info()
  }
  
  class GstBaseTransform {
    +transform()
    +transform_caps()
    +transform_size()
  }
  
  class GstElement {
    +change_state()
  }
}

package "MSF Filter Elements" MSF_COLOR {
  abstract class AlgorithmElement {
    #algorithm_params: AlgorithmParams
    +process_frame()
    +update_meta()
  }
  
  class ImageRegistration {
    -template_buffer: GstBuffer*
    -registration_method: RegistrationMethod
    +register_images()
    +calculate_transform()
  }
  
  class ElectronicStabilization {
    -motion_vectors: MotionVector[]
    -stabilization_buffer: GstBuffer*
    +detect_motion()
    +compensate_motion()
  }
  
  class RadiometricCorrection {
    -calibration_data: CalibrationData
    +apply_correction()
    +update_coefficients()
  }
  
  class CloudDetection {
    -cloud_model: CloudModel
    -threshold_params: ThresholdParams
    +detect_clouds()
    +generate_mask()
  }
  
  abstract class InferenceElement {
    #model_path: gchar*
    #inference_engine: InferenceEngine*
    +load_model()
    +run_inference()
  }
  
  class ObjectDetection {
    -detection_model: DetectionModel
    -nms_threshold: gfloat
    +detect_objects()
    +post_process()
  }
  
  class Classification {
    -classification_model: ClassificationModel
    -class_labels: gchar**
    +classify_image()
    +get_confidence()
  }
}

GstElement <|-- GstBaseTransform
GstBaseTransform <|-- GstVideoFilter
GstVideoFilter <|-- AlgorithmElement
AlgorithmElement <|-- ImageRegistration
AlgorithmElement <|-- ElectronicStabilization
AlgorithmElement <|-- RadiometricCorrection
AlgorithmElement <|-- CloudDetection
GstBaseTransform <|-- InferenceElement
InferenceElement <|-- ObjectDetection
InferenceElement <|-- Classification

@enduml
```

### AlgorithmElement 设计

`AlgorithmElement` 是所有算法 Filter 的基类，提供统一的接口和处理流程。

**核心设计思想：**
1. **接口抽象**：通过 `IAlgorithmProcessor` 接口定义算法处理逻辑
2. **工厂模式**：使用 `AlgorithmFactory` 动态创建处理器实例
3. **属性系统**：统一的属性注册和访问机制
4. **元数据传递**：自动处理 GstMeta 的传递和更新

**数据处理流程：**

```plantuml
@startuml
!theme plain

start

:接收 GstBuffer;

:映射视频帧 (GstVideoFrame);

if (是否有处理器?) then (是)
  :调用 processor->ProcessFrame();
  
  if (处理成功?) then (是)
    :更新元数据;
  else (否)
    :返回错误;
    stop
  endif
else (否)
  :直接通过;
endif

:解除映射;

:输出 GstBuffer;

stop

@enduml
```

## Sink Elements 架构

Sink Elements 负责将处理后的数据输出到各种目标。

```plantuml
@startuml Sink_Elements
!define GSTREAMER_COLOR #E6F3FF
!define MSF_COLOR #FFE6E6

package "GStreamer Core" GSTREAMER_COLOR {
  class GstBaseSink {
    +render()
    +preroll()
    +set_caps()
  }
  
  class GstVideoSink {
    +show_frame()
  }
  
  class GstElement {
    +change_state()
  }
}

package "MSF Sink Elements" MSF_COLOR {
  abstract class MsfSinkElement {
    #output_path: gchar*
    #meta_preservation: gboolean
    +save_metadata()
  }
  
  class ImageSink {
    -file_format: ImageFormat
    -compression_level: gint
    +write_geotiff()
    +preserve_geo_info()
  }
  
  class MetaDataSink {
    -database_connection: DatabaseConnection
    -queue_connection: QueueConnection
    +write_to_database()
    +publish_to_queue()
  }
  
  class DisplaySink {
    -display_window: DisplayWindow
    -color_mapping: ColorMapping
    -zoom_level: gfloat
    +render_multiband()
    +apply_stretch()
    +handle_user_interaction()
  }
  
  class NetworkSink {
    -network_protocol: Protocol
    -destination_address: gchar*
    +stream_over_network()
  }
}

GstElement <|-- GstBaseSink
GstBaseSink <|-- GstVideoSink
GstBaseSink <|-- MsfSinkElement
MsfSinkElement <|-- ImageSink
MsfSinkElement <|-- MetaDataSink
GstVideoSink <|-- DisplaySink
MsfSinkElement <|-- NetworkSink

@enduml
```

## 元数据系统
MSF 使用 GStreamer 的 GstMeta 机制实现元数据传递。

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

## 管道处理流程

完整的数据处理流程示例：

```plantuml
@startuml
!theme plain

participant "BinFileSrc" as src
participant "AlgorithmElement" as algo
participant "YOLOv8Processor" as yolo
participant "ImageSink" as sink

activate src
src -> src: 读取影像文件
src -> src: 创建 GstBuffer
src -> src: 附加 RsImageMeta

src -> algo: 推送 GstBuffer
activate algo
algo -> algo: 映射视频帧
algo -> yolo: ProcessFrame(frame)
activate yolo
yolo -> yolo: 预处理图像
yolo -> yolo: 模型推理
yolo -> yolo: 后处理结果
yolo -> yolo: 绘制检测框
yolo --> algo: GST_FLOW_OK
deactivate yolo
algo -> algo: 更新元数据
algo -> sink: 推送 GstBuffer
deactivate algo

activate sink
sink -> sink: 编码图像
sink -> sink: 写入文件
sink -> sink: 保存元数据
deactivate sink

deactivate src

@enduml
```

## 插件加载机制

MSF 插件通过 GStreamer 的插件系统加载。

### 插件注册流程

```plantuml
@startuml
!theme plain

participant "GStreamer" as gst
participant "plugin_init" as init
participant "AlgorithmFactory" as factory
participant "DEFINE_GST_ALGORITHM_ELEMENT" as macro

gst -> init: 加载插件 (dlopen)
activate init

init -> factory: GetInstance()
activate factory
factory --> init: 单例实例
deactivate factory

init -> macro: 展开注册宏
activate macro
macro -> factory: RegisterProcessor()
macro -> gst: gst_element_register()
macro --> init: 注册完成
deactivate macro

init --> gst: TRUE
deactivate init

gst -> gst: 插件可用

@enduml
```

### 元素创建流程

```plantuml
@startuml
!theme plain

participant "用户" as user
participant "GStreamer" as gst
participant "AlgorithmElement" as elem
participant "AlgorithmFactory" as factory
participant "YOLOv8Processor" as processor

user -> gst: gst_element_factory_make("Yolov8Detection")
activate gst

gst -> elem: 创建元素实例
activate elem

elem -> factory: CreateProcessor("yolov8")
activate factory

factory -> processor: new YOLOv8Processor()
activate processor
processor --> factory: 实例
deactivate processor

factory --> elem: std::unique_ptr<processor>
deactivate factory

elem --> gst: GstElement*
deactivate elem

gst --> user: 元素实例
deactivate gst

@enduml
```

## 性能优化

### 零拷贝数据传递

MSF 使用 GStreamer 的零拷贝机制，避免不必要的内存拷贝：

1. **GstBuffer 复用**：在管道中复用 Buffer，减少分配开销
2. **内存映射**：使用 `gst_video_frame_map()` 直接访问数据
3. **缓冲池**：使用 GstBufferPool 管理内存

### 硬件加速

支持多种硬件加速方案：

1. **MPS (Metal Performance Shaders)**: macOS 上的 GPU 加速
2. **CUDA**: NVIDIA GPU 加速
3. **OpenCL**: 跨平台 GPU 加速
4. **NPU**: 专用神经网络处理器

### 多线程处理

利用 GStreamer 的多线程能力：

1. **Queue 元素**：在元素间插入 Queue 实现异步处理
2. **线程池**：算法处理器内部使用线程池并行处理
3. **批处理**：对批量数据进行并行推理

## 扩展性设计

MSF 框架具有良好的扩展性：

### 添加新的 Source

1. 继承 `GstPushSrc` 或 `GstBaseSrc`
2. 实现 `create()`、`start()`、`stop()` 等方法
3. 注册到 GStreamer 插件系统

### 添加新的 Filter

1. 实现 `IAlgorithmProcessor` 接口
2. 使用 `DEFINE_GST_ALGORITHM_ELEMENT` 宏注册
3. 编译并安装插件

详细步骤请参考 [Hello MSF Filter 教程](/tutorial/hello-filter)。

### 添加新的 Sink

1. 继承 `GstBaseSink` 或 `GstVideoSink`
2. 实现 `render()` 等方法
3. 注册到 GStreamer 插件系统

## 下一步

- 学习 [插件开发指南](/development/plugin-system) 了解插件系统详情
- 查看 [属性系统](/development/property-system) 了解属性注册机制
- 阅读 [API 参考](/api/) 了解详细接口文档

