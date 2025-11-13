# 项目介绍

## MSF 是什么？

MSF（MediaStream Forge）是基于 GStreamer 构建的跨平台遥感影像处理框架。该框架充分利用 GStreamer 的管道化数据处理架构，为遥感影像处理提供了一个灵活、高效、可扩展的解决方案。

## 设计理念

### 高内聚、低耦合

各功能模块职责明确，模块间依赖最小化。每个插件都是独立的功能单元，可以单独开发、测试和部署。

### 管道化处理

基于 GStreamer 的数据流管道架构，数据以流式方式在各个元素之间传递，实现高效的流水线处理。

```plantuml
@startuml
!theme plain

rectangle "Source\n(数据源)" as src #lightblue
rectangle "Filter 1\n(处理模块)" as f1 #lightgreen
rectangle "Filter 2\n(处理模块)" as f2 #lightgreen
rectangle "Sink\n(输出模块)" as sink #lightyellow

src -right-> f1 : 视频流
f1 -right-> f2 : 处理后的流
f2 -right-> sink : 最终输出

note bottom of src
  从文件或设备
  读取影像数据
end note

note bottom of f1
  算法处理
  (如目标检测)
end note

note bottom of f2
  算法处理
  (如目标追踪)
end note

note bottom of sink
  输出到文件
  或显示设备
end note

@enduml
```

### 可扩展性

支持插件式功能模块扩展。开发者可以轻松添加新的算法处理器，无需修改框架核心代码。

### 跨平台

支持 Windows、Linux、macOS 等主流操作系统，并提供交叉编译支持。

## 核心功能模块

MSF 框架包含以下核心功能模块：

### 1. Source Elements（数据源模块）

负责从各种数据源读取原始数据。

**RsRawSrc（遥感原始数据源）**
- **BinFileSrc**: 从文件系统读取各种格式的遥感影像文件
  - 支持格式：GeoTIFF、ENVI、.img、国产卫星格式等
  - 继承自：`GstPushSrc`
  - 特点：解析并附加参数数据（元数据）

- **DeviceSrc**: 从实时设备读取影像数据
  - 支持设备：相机、FPGA 接口等
  - 继承自：`GstPushSrc`
  - 特点：时钟源匹配、推流策略管理

**MetaDataSrc（元数据源）**
- **GnssDataSrc**: 读取 GNSS 广播信息
- **StarSensorSrc**: 读取星敏感器信息
- **OrbitDataSrc**: 读取轨道参数数据

### 2. Filter/Transform Elements（处理模块）

负责对影像数据进行各种处理。

**Algorithm Elements（算法处理模块）**

进行 CPU 密集型影像处理算法：
- **ImageRegistration**: 影像配准
- **ElectronicStabilization**: 电子防抖
- **RadiometricCorrection**: 辐射校正
- **CloudDetection**: 云检测
- **MonteCarloSimulation**: 蒙特卡洛仿真
- **ImageFusion**: 图像融合
- **ImageGeolocation**: 影像定位

技术特点：
- 优先继承：`GstVideoFilter`
- 备选继承：`GstBaseTransform`（当需求超出 VideoFilter 能力范围时）

**Inference Elements（推理模块）**

基于机器学习模型的推理处理：
- **ObjectDetection**: 目标检测（YOLOv8、Faster R-CNN 等）
- **Classification**: 分类识别
- **SituationAwareness**: 态势感知

技术支持：
- 推理引擎：TensorRT、ONNX Runtime、NCNN、LibTorch 等
- 硬件加速：GPU、NPU、FPGA、MPS 等

### 3. Sink Elements（输出模块）

负责将处理后的数据输出到各种目标。

**ImageSink（图像输出）**
- 支持格式：GeoTIFF、PNG、JPEG 等
- 保持元数据：地理信息、投影参数等

**MetaDataSink（元数据输出）**
- 数据库存储：PostGIS、MongoDB 等
- 消息队列：Kafka、RabbitMQ 等

**DisplaySink（显示输出）**
- 多波段渲染支持
- 地理坐标显示
- 实时数据拉伸

### 4. MetaData Elements（元数据模块）

提供自定义的 GstMeta 结构体和元数据操作 API。

**主要 Meta 类型：**
- **RsImageMeta**: 存储遥感影像元数据（地理信息、投影字符串、波段数等）
- **TargetsMeta**: 存储目标检测结果
- **GnssMeta**: 存储 GNSS 导航数据
- **StarSensorMeta**: 存储星敏感器导航数据
- **OrbitMeta**: 存储轨道参数
- **CameraMeta**: 存储相机参数

**MetaData API：**
- `msf_meta_add()`: 添加元数据
- `msf_meta_get()`: 获取元数据
- `msf_meta_update()`: 更新元数据
- `msf_meta_remove()`: 移除元数据

### 5. MetaSync Elements（元数据同步模块）

基于 PTS 时间戳的元数据同步。

**TimeSync（时间同步）**
- 双 Sink Pad 设计：
  - Image Sink Pad：接收 video/x-raw 数据
  - Meta Sink Pad：接收 application/x-meta-data 数据
- 时间匹配算法：最近时间戳匹配或插值计算
- 输出：附加同步元数据的图像 Buffer

### 6. 辅助功能模块

**ConfigManager（配置管理）**
- 参数配置文件管理
- 运行时参数调整
- 配置验证和默认值处理

**LogManager（日志管理）**
- 分级日志记录
- 性能监控
- 调试信息输出

**MemoryManager（内存管理）**
- 缓冲池管理
- 内存使用优化
- 垃圾回收策略

**PluginManager（插件管理）**
- 动态加载插件
- 插件依赖管理
- 版本兼容性检查

## 技术栈

### 核心依赖

- **GStreamer 1.16+**: 多媒体框架，提供管道化数据处理能力
- **OpenCV 4.x**: 计算机视觉库，提供图像处理算法
- **LibTorch 2.x**: PyTorch C++ 接口，提供深度学习推理能力
- **Eigen3**: C++ 线性代数库，提供高效的矩阵运算

### 构建工具

- **Meson**: 现代化的构建系统
- **Ninja**: 快速的构建工具
- **pkg-config**: 依赖管理工具

### 硬件加速

- **Metal Performance Shaders (MPS)**: macOS 硬件加速
- **CUDA**: NVIDIA GPU 加速
- **OpenCL**: 跨平台 GPU 加速
- **Lynxi NPU**: 灵汐 NPU 加速（交叉编译支持）

## 应用场景

MSF 框架可以应用于以下场景：

### 遥感影像处理

- 卫星影像预处理（辐射校正、几何校正）
- 影像配准与融合
- 云检测与去云
- 影像增强与分割

### 目标检测与追踪

- 实时视频目标检测（车辆、行人、建筑物等）
- 多目标追踪与关联
- 目标行为分析

### 视频流处理

- 实时视频流分析
- 视频编解码与转码
- 视频增强与稳定

### 边缘计算

- 嵌入式设备上的实时处理
- 低功耗硬件加速
- 分布式处理

## 下一步

- 阅读 [快速开始](/guide/quick-start) 了解如何搭建开发环境
- 查看 [架构设计](/guide/architecture) 深入了解系统架构
- 尝试 [Hello MSF Filter](/tutorial/hello-filter) 教程创建你的第一个插件

