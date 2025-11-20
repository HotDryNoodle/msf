# YOLOv8 目标检测示例

本文档介绍如何使用 MSF 的 YOLOv8 检测插件进行实时目标检测。

## 概述

YOLOv8 是最先进的目标检测算法，MSF 提供了基于 LibTorch 的 YOLOv8 实现，支持：
- MPS (Metal Performance Shaders) 硬件加速（macOS）
- CUDA 加速（NVIDIA GPU）
- CPU 推理
- 实时视频流处理
- 可配置的检测参数

## 前置条件

### 1. 已构建 MSF 项目

```bash
cd /path/to/msf
./build.sh rebuild
```

### 2. 准备模型文件

默认使用 `data/yolov8n_mps.torchscript`。

如果没有模型文件，可以转换 YOLOv8 模型：

```python
from ultralytics import YOLO

# 加载模型
model = YOLO('yolov8n.pt')

# 导出为 TorchScript
model.export(format='torchscript')
```

### 3. 准备测试视频

示例使用 `data/test_fruit.mp4`，你也可以使用自己的视频文件。

## 快速开始

### 运行测试脚本

```bash
cd tests/yolov8_detection
./yolov8_detection_test.sh
```

输出视频将保存为 `yolov8_detection_output.mp4`。

## 使用方法

### 基本管道

```bash
GST_PLUGIN_PATH=./MSF_PLUGINS/darwin-arm64 \
gst-launch-1.0 \
    filesrc location=data/test_fruit.mp4 ! \
    decodebin ! \
    videoconvert ! \
    Yolov8Detection model-path=data/yolov8n_mps.torchscript ! \
    videoconvert ! \
    x264enc ! \
    mp4mux ! \
    filesink location=output.mp4
```

### 实时摄像头检测

```bash
GST_PLUGIN_PATH=./MSF_PLUGINS/darwin-arm64 \
gst-launch-1.0 \
    avfvideosrc ! \
    videoconvert ! \
    Yolov8Detection ! \
    videoconvert ! \
    autovideosink
```

## 配置参数

### 可用属性

| 属性 | 类型 | 默认值 | 描述 |
|-----|------|--------|------|
| `model-path` | String | `data/yolov8n_mps.torchscript` | 模型文件路径 |
| `input-size` | Integer | 640 | 输入图像大小 |
| `confidence-threshold` | Float | 0.5 | 置信度阈值 (0.0-1.0) |
| `nms-threshold` | Float | 0.45 | NMS 阈值 (0.0-1.0) |
| `use-mps` | Boolean | true | 启用 MPS 加速 |
| `draw-detections` | Boolean | true | 绘制检测框 |

### 调整参数示例

```bash
gst-launch-1.0 \
    filesrc location=input.mp4 ! \
    decodebin ! \
    videoconvert ! \
    Yolov8Detection \
        model-path=data/yolov8s.torchscript \
        input-size=1280 \
        confidence-threshold=0.6 \
        nms-threshold=0.4 \
        use-mps=true \
        draw-detections=true ! \
    videoconvert ! \
    autovideosink
```

## 性能优化

### 选择合适的模型

| 模型 | 精度 | 速度 | 适用场景 |
|-----|------|------|---------|
| yolov8n | 低 | 快 | 实时应用 |
| yolov8s | 中 | 中 | 一般应用 |
| yolov8m | 高 | 慢 | 精度要求高 |
| yolov8l | 很高 | 很慢 | 离线处理 |

### 调整输入大小

```bash
# 快速模式（降低精度）
input-size=416

# 平衡模式
input-size=640

# 高精度模式（降低速度）
input-size=1280
```

### 启用硬件加速

```bash
# macOS M1/M2 - 使用 MPS
use-mps=true

# 检查是否使用 MPS
export GST_DEBUG=Yolov8Detection:4
# 查看日志中的 "Using MPS device" 或 "Using CPU device"
```

## 检测结果说明

### 输出格式

每个检测框包含：
- **类别名称**: 如 "person", "car", "dog" 等
- **置信度**: 0.0-1.0 范围的浮点数
- **边界框**: (x, y, width, height)

### 可视化

如果 `draw-detections=true`，输出视频会包含：
- 彩色边界框（不同类别不同颜色）
- 类别标签和置信度
- 实时帧率显示（可选）

## 常见问题

### 问题 1: 模型文件找不到

**错误信息：**
```
Error: Model file not found: data/yolov8n_mps.torchscript
```

**解决方法：**
- 检查模型文件路径
- 确保文件存在且可读
- 使用绝对路径

### 问题 2: MPS 不可用

**警告信息：**
```
Warning: MPS not available, using CPU device
```

**原因：**
- 非 M1/M2 Mac
- PyTorch 未编译 MPS 支持

**解决方法：**
- 继续使用 CPU（自动回退）
- 或升级到支持 MPS 的系统

### 问题 3: 检测速度慢

**解决方法：**
1. 降低输入大小：`input-size=416`
2. 使用更小的模型：`yolov8n`
3. 启用硬件加速：`use-mps=true`
4. 提高置信度阈值：`confidence-threshold=0.7`

### 问题 4: 检测不准确

**解决方法：**
1. 提高输入大小：`input-size=1280`
2. 使用更大的模型：`yolov8m` 或 `yolov8l`
3. 降低置信度阈值：`confidence-threshold=0.3`
4. 调整 NMS 阈值：`nms-threshold=0.3`

## 高级用法

### 保存检测结果到文件

创建自定义脚本处理检测结果。

### 多视频源并行检测

```bash
gst-launch-1.0 \
    compositor name=mix ! videoconvert ! autovideosink \
    filesrc location=video1.mp4 ! decodebin ! queue ! Yolov8Detection ! videoconvert ! mix. \
    filesrc location=video2.mp4 ! decodebin ! queue ! Yolov8Detection ! videoconvert ! mix.
```

## 相关示例

- [DeepSort 多目标追踪](/examples/deepsort-tracking) - 结合检测和追踪
- [GStreamer 管道示例](/examples/pipeline-examples) - 更多管道配置

## 参考资料

- [YOLOv8 官方文档](https://docs.ultralytics.com/)
- [属性系统](/development/property-system) - 了解如何配置属性
- [插件开发指南](/development/plugin-system) - 开发自己的检测器

