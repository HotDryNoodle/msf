# 图片分类管道测试准备清单

## 📋 测试条件检查

### ✅ 1. 编译和插件安装

- [x] 项目已成功编译
- [x] 插件已安装到 `MSF_PLUGINS/darwin-aarch64/` 目录
- [x] 插件包含以下三个元素：
  - `ImgScanSrc` (Source plugin: msfsrc)
  - `ImgClassifier` (Filter plugin: msffilters)  
  - `ClassFileSink` (Sink plugin: msfsinks)

### ✅ 2. 模型和数据文件

#### 模型文件 (已验证)
- **路径**: `data/mobilenet/mobilenet_v2.torchscript`
- **格式**: TorchScript (.torchscript)
- **输入尺寸**: 224x224
- **类别数**: 1000 (ImageNet)
- **状态**: ✅ 已验证可用

#### 标签文件 (已验证)
- **路径**: `data/mobilenet/imagenet_classes.txt`
- **格式**: 每行一个类别名称（1000 行）
- **状态**: ✅ 已验证可用

#### 测试图片 (已验证)
- **路径**: `data/classification/`
- **数量**: 30 张测试图片
- **格式**: JPG (RGB)
- **文件名**: `test_image_001.jpg` ~ `test_image_030.jpg`
- **状态**: ✅ 已验证可用

### ✅ 3. 系统依赖

#### GStreamer 工具
```bash
# 检查 GStreamer 是否安装
gst-inspect-1.0 --version
gst-launch-1.0 --version
```

#### GStreamer 标准元素
测试脚本需要以下标准 GStreamer 元素：
- `videoconvert` (用于格式转换)

### ✅ 4. 环境变量

测试脚本会自动设置：
```bash
export GST_PLUGIN_PATH="MSF_PLUGINS/darwin-aarch64:$GST_PLUGIN_PATH"
```

## 🚀 运行测试

### 快速测试

```bash
cd /path/to/msf
./tests/classification/test_image_classification.sh
```

### 测试脚本功能

1. **自动检查**：
   - ✅ 插件目录是否存在
   - ✅ 输入图片目录是否存在
   - ✅ 模型文件是否存在
   - ✅ 标签文件是否存在
   - ✅ GStreamer 元素是否注册

2. **执行流程**：
   - 扫描 `data/classification/` 目录下的图片
   - 使用 MobileNetV2 模型进行分类
   - 将分类结果保存到 `output_classes/` 目录
   - 按类别 ID 组织输出文件

3. **输出结果**：
   - 分类后的图片按类别存储在 `output_classes/<class_id>/` 目录
   - 管道执行日志保存在 `output_classes/pipeline.log`
   - 显示统计信息（每个类别的图片数量）

### 预期输出结构

```
output_classes/
├── pipeline.log              # 管道执行日志
├── 0/                        # 类别 0 的图片
│   ├── test_image_001.jpg
│   └── ...
├── 1/                        # 类别 1 的图片
│   └── ...
└── ...
```

## 🔧 测试参数说明

### ImgScanSrc 参数
- `directory`: 输入图片目录 (`data/classification`)
- `recursive`: 是否递归扫描子目录 (默认: `false`)
- `extensions`: 支持的文件扩展名 (`jpg,png,jpeg`)

### ImgClassifier 参数
- `model-path`: TorchScript 模型路径 (`data/mobilenet/mobilenet_v2.torchscript`)
- `labels-file`: 标签文件路径 (`data/mobilenet/imagenet_classes.txt`)
- `input-size`: 模型输入尺寸 (默认: `224`)
- `use-mps`: 是否使用 MPS 加速 (macOS, 默认: `true`)

### ClassFileSink 参数
- `output-directory`: 输出根目录 (`output_classes`)
- `preserve-path`: 是否保留原文件的相对路径 (默认: `false`)

## 📊 验证测试结果

### 1. 检查输出目录

```bash
ls -la output_classes/
find output_classes -type f | wc -l  # 统计输出图片数量
```

### 2. 检查分类结果

```bash
# 查看每个类别的图片数量
for dir in output_classes/*/; do
    echo "$(basename $dir): $(ls -1 "$dir" | wc -l) images"
done
```

### 3. 查看管道日志

```bash
cat output_classes/pipeline.log
```

## ❗ 常见问题

### 问题 1: 插件未找到

**错误**: `ImgScanSrc not found`

**解决方案**:
```bash
# 确认插件路径
ls -la MSF_PLUGINS/darwin-aarch64/

# 手动设置插件路径
export GST_PLUGIN_PATH="$(pwd)/MSF_PLUGINS/darwin-aarch64:$GST_PLUGIN_PATH"

# 验证插件加载
gst-inspect-1.0 ImgScanSrc
```

### 问题 2: 模型加载失败

**错误**: `Failed to load model`

**解决方案**:
- 确认模型文件路径正确
- 检查模型文件是否损坏
- 确认模型是 TorchScript 格式

### 问题 3: 没有输出图片

**可能原因**:
- 输入图片格式不支持
- 管道执行出错（检查 `pipeline.log`）
- 分类结果为空

**解决方案**:
```bash
# 查看详细日志
cat output_classes/pipeline.log

# 检查输入图片
ls -la data/classification/*.jpg
```

## 📝 参考

- 模型信息: `data/mobilenet/mobilenet_info.txt`
- 测试图片信息: `data/classification/test_data_info.txt`
- Python 测试脚本: `test_mobilenetv2.py`
- 示例文档: `docs/examples/image-classification.md`

