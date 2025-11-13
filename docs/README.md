# MSF 遥感影像处理框架

> MSF（MediaStream Forge）是基于GStreamer构建的跨平台遥感影像处理框架

## 项目简介

MSF 框架充分利用 GStreamer 的管道化数据处理架构，提供高内聚、低耦合的设计理念，具有强大的创造性和可塑性。该框架旨在支撑遥感影像处理功能模块的开发及其最终管线处理流的实现。

## 核心特性

- 🎯 **高内聚、低耦合**: 各功能模块职责明确，模块间依赖最小化
- 🔄 **管道化处理**: 基于GStreamer的数据流管道架构
- 🔌 **可扩展性**: 支持插件式功能模块扩展
- 🌐 **跨平台**: 支持 Windows、Linux、macOS 等主流操作系统
- ⚡ **硬件加速**: 支持 MPS、GPU、NPU 等硬件加速

## 快速导航

### 入门指南

- [项目介绍](/guide/introduction) - 了解 MSF 的核心概念和架构
- [快速开始](/guide/quick-start) - 快速搭建开发环境
- [架构设计](/guide/architecture) - 深入了解系统架构

### 构建系统

- [环境依赖](/build/environment) - 安装必要的依赖库
- [Meson 构建系统](/build/meson-intro) - Meson 构建框架介绍
- [构建步骤](/build/build-process) - 编译和安装 MSF

### 开发教程

- [Hello MSF Filter](/tutorial/hello-filter) - 创建你的第一个 Filter 插件
- [算法处理器开发](/tutorial/algorithm-processor) - 开发自定义算法处理器
- [测试脚本编写](/tutorial/testing) - 编写 GStreamer 管道测试脚本

### 深入开发

- [插件系统概述](/development/plugin-system) - MSF 插件系统设计
- [属性系统](/development/property-system) - 插件属性注册与设置机制
- [算法工厂模式](/development/algorithm-factory) - 算法工厂设计模式

### API 文档

- [IAlgorithmProcessor 接口](/api/algorithm-processor) - 算法处理器核心接口
- [属性系统 API](/api/property-system) - PropertyValue 和 PropertyDefinition
- [元数据系统](/api/metadata-system) - RsImageMeta 和元数据操作

### 应用示例

- [YOLOv8 目标检测](/examples/yolov8-detection) - 基于 YOLOv8 的目标检测示例
- [DeepSort 多目标追踪](/examples/deepsort-tracking) - DeepSort 追踪算法集成
- [GStreamer 管道示例](/examples/pipeline-examples) - 常用管道配置

## 核心功能模块

### Source Elements（数据源）

- **BinFileSrc**: 从文件系统读取遥感影像文件
- **DeviceSrc**: 从实时设备读取影像数据
- **MetaDataSrc**: 读取和处理元数据源

### Filter Elements（处理模块）

- **Algorithm Elements**: CPU密集型影像处理算法
  - 影像配准、电子防抖、辐射校正、云检测等
- **Inference Elements**: 基于机器学习模型的推理处理
  - 目标检测、分类识别、态势感知等

### Sink Elements（输出模块）

- **ImageSink**: 将处理后的图像数据写入文件
- **MetaDataSink**: 将元数据写入存储系统
- **DisplaySink**: 实时显示处理结果

## 技术栈

- **核心框架**: GStreamer 1.16+
- **构建系统**: Meson + Ninja
- **图像处理**: OpenCV 4.x
- **深度学习**: LibTorch 2.x
- **线性代数**: Eigen3
- **硬件加速**: Metal Performance Shaders (macOS)

## 支持平台

| 平台 | 架构 | 状态 |
|------|------|------|
| macOS | ARM64 (M1/M2) | ✅ 完全支持 |
| macOS | x86_64 | ✅ 完全支持 |
| Linux | x86_64 | ✅ 完全支持 |
| Linux | ARM64 | ✅ 交叉编译支持 |
| Windows | x86_64 | 🚧 开发中 |

## 快速开始

### 1. 克隆项目

```bash
git clone <repository-url>
cd msf
```

### 2. 安装依赖

```bash
# macOS
brew install gstreamer opencv eigen

# Linux
apt-get install libgstreamer1.0-dev libopencv-dev libeigen3-dev
```

### 3. 构建项目

```bash
./build.sh setup
./build.sh compile
./build.sh install
```

### 4. 运行示例

```bash
cd tests/yolov8_detection
./yolov8_detection_test.sh
```

详细步骤请参考 [快速开始](/guide/quick-start) 文档。

## 社区与支持

- 📚 [完整文档](/) - 浏览完整的技术文档
- ❓ [常见问题](/faq/) - 查看常见问题解答
- 📝 [更新记录](/changelog/) - 了解版本更新历史

## 许可证

MIT License

---

**开始探索 MSF 框架，构建你的遥感影像处理管道！**

