# YOLOv8 Object Detection Plugin Test

这个目录包含了用于测试YOLOv8对象检测插件的脚本和文档。

## 前置条件

1. **已构建的MSF项目**
   ```bash
   cd /path/to/msf
   meson setup builddir --cross-file config/darwin.ini
   ninja -C builddir
   ```

2. **YOLOv8 TorchScript模型**
   - 默认模型路径：`data/yolov8n_mps.torchscript`
   - 您可以从官方YOLOv8仓库下载预训练模型并转换为TorchScript格式

3. **测试视频文件**
   - 默认视频路径：`data/test_fruit.mp4`
   - 支持任何GStreamer能解码的视频格式

4. **依赖库**
   - OpenCV 4.x
   - PyTorch (libtorch) 2.8.0+
   - GStreamer 1.0

## 使用方法

### 基本测试
使用默认参数运行测试：
```bash
./yolov8_detection_test.sh
```

### 自定义参数
指定自己的视频和模型文件：
```bash
./yolov8_detection_test.sh -f /path/to/your/video.mp4 -m /path/to/your/model.torchscript
```

### 查看帮助
```bash
./yolov8_detection_test.sh -h
```

## 参数说明

| 参数 | 长选项 | 描述 | 默认值 |
|------|--------|------|--------|
| `-f` | `--file` | 指定输入视频文件 | `data/test_fruit.mp4` |
| `-m` | `--model` | 指定YOLOv8模型文件 | `data/yolov8n_mps.torchscript` |
| `-h` | `--help` | 显示帮助信息 | - |

## 输出文件

测试脚本会生成以下文件：
- `yolov8_detection_output.mp4` - 包含检测结果的输出视频，带有边界框和类别标签

## 模型配置

YOLOv8处理器支持以下GStreamer属性：
- `model-path`: 模型文件路径
- `confidence-threshold`: 置信度阈值 (默认: 0.25)
- `nms-threshold`: NMS阈值 (默认: 0.45)
- `draw-detections`: 是否绘制检测结果 (默认: true)
- `use-mps`: 是否使用MPS加速 (默认: true，仅macOS M芯片)

## 故障排除

### 1. 找不到YOLOv8元素
```bash
# 检查插件是否正确安装
gst-inspect-1.0 --print-all | grep yolov8
```

### 2. 模型文件问题
确保YOLOv8模型文件：
- 是TorchScript格式 (`.torchscript` 或 `.pt`)
- 与当前PyTorch版本兼容
- 文件路径正确

### 3. MPS设备错误
如果在macOS上遇到MPS相关错误，插件会自动回退到CPU模式。

### 4. 调试信息
脚本会自动设置`GST_DEBUG=yolov8detection:4`来显示详细的调试信息。

## 性能说明

- **macOS M芯片**: 优先使用MPS加速，通常比CPU快3-5倍
- **CPU模式**: 自动回退，所有平台都支持
- **实时性**: 取决于模型大小、输入分辨率和硬件配置

## 示例输出

成功运行时，您会看到类似如下的输出：
```
[INFO] Project root: /path/to/msf
[INFO] Using video file: data/test_fruit.mp4
[INFO] Using model file: data/yolov8n_mps.torchscript
[SUCCESS] YOLOv8 detection element 'yolov8detection' found!
[INFO] Launching YOLOv8 detection pipeline >>>
[SUCCESS] YOLOv8 detection output file created: yolov8_detection_output.mp4
```

