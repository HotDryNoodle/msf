# 快速开始

本指南将帮助你快速搭建 MSF 开发环境并运行第一个示例。

## 系统要求

### 硬件要求

- **CPU**: x86_64 或 ARM64 架构
- **内存**: 至少 4GB RAM（推荐 8GB 以上）
- **磁盘空间**: 至少 5GB 可用空间

### 支持的操作系统

| 操作系统 | 版本 | 状态 |
|---------|------|------|
| macOS | 10.14+ | ✅ 完全支持 |
| Ubuntu | 18.04+ | ✅ 完全支持 |
| Debian | 10+ | ✅ 完全支持 |
| CentOS | 7+ | ✅ 完全支持 |
| Windows | 10+ | 🚧 开发中 |

## 安装依赖

### macOS

使用 Homebrew 安装依赖：

```bash
# 安装 Homebrew（如果尚未安装）
/bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"

# 安装依赖
brew install meson ninja pkg-config
brew install gstreamer gst-plugins-base gst-plugins-good gst-plugins-bad
brew install opencv eigen
```

### Ubuntu/Debian

```bash
# 更新包列表
sudo apt-get update

# 安装构建工具
sudo apt-get install -y meson ninja-build pkg-config

# 安装 GStreamer
sudo apt-get install -y \
    libgstreamer1.0-dev \
    libgstreamer-plugins-base1.0-dev \
    libgstreamer-plugins-good1.0-dev \
    libgstreamer-plugins-bad1.0-dev

# 安装 OpenCV 和 Eigen
sudo apt-get install -y libopencv-dev libeigen3-dev
```

### CentOS/RHEL

```bash
# 安装 EPEL 仓库
sudo yum install -y epel-release

# 安装构建工具
sudo yum install -y meson ninja-build pkg-config

# 安装 GStreamer
sudo yum install -y \
    gstreamer1-devel \
    gstreamer1-plugins-base-devel

# 安装 OpenCV 和 Eigen
sudo yum install -y opencv-devel eigen3-devel
```

### 验证依赖安装

```bash
# 检查 Meson
meson --version

# 检查 GStreamer
gst-inspect-1.0 --version

# 检查 pkg-config
pkg-config --modversion gstreamer-1.0
pkg-config --modversion opencv4
```

## 克隆项目

```bash
# 克隆项目仓库
git clone <repository-url>
cd msf

# 查看项目结构
tree -L 2 -d
```

项目目录结构：

```
msf/
├── build.sh              # 构建脚本
├── config/               # 平台配置文件
├── data/                 # 测试数据和模型
├── docs/                 # 文档
├── source/               # 源代码
│   ├── filter/          # Filter 插件
│   ├── src/             # Source 插件
│   ├── sink/            # Sink 插件
│   └── public/          # 公共头文件
├── subprojects/         # 子项目依赖
├── tests/               # 测试脚本
└── meson.build          # 主构建文件
```

## 构建项目

MSF 使用 Meson 构建系统。我们提供了便捷的 `build.sh` 脚本来简化构建过程。

### 使用 build.sh 脚本

#### 1. 配置构建环境

```bash
./build.sh setup
```

该命令会：
- 自动检测当前平台（Darwin/Linux/Windows）
- 选择对应的配置文件（`config/darwin.ini` 或 `config/linux.ini`）
- 创建 `builddir` 构建目录
- 配置 Meson 项目

#### 2. 编译项目

```bash
./build.sh compile
```

该命令会编译所有源代码并生成插件库。

#### 3. 安装插件

```bash
./build.sh install
```

该命令会将插件安装到 `MSF_PLUGINS/` 目录。

### 一键构建

你也可以使用 `rebuild` 命令一次完成所有步骤：

```bash
./build.sh rebuild
```

### 构建选项

`build.sh` 脚本支持以下选项：

```bash
# 查看帮助信息
./build.sh --help

# 使用指定配置文件
./build.sh setup config/darwin.ini

# 交叉编译（针对 Linux ARM64）
./build.sh setup --cross-file config/cross-lin-aarch64.ini

# 重新配置（保留构建目录）
./build.sh setup --reconfigure

# 清空构建目录重新开始
./build.sh setup --wipe

# 清理构建
./build.sh clean
```

### 手动使用 Meson

如果你更喜欢直接使用 Meson：

```bash
# 配置（macOS）
meson setup builddir --native-file config/darwin.ini

# 配置（Linux）
meson setup builddir --native-file config/linux.ini

# 编译
meson compile -C builddir

# 安装
meson install -C builddir
```

## 验证安装

### 检查插件是否安装成功

```bash
# 设置插件路径
export GST_PLUGIN_PATH=$PWD/MSF_PLUGINS/darwin-arm64

# 或者 Linux
export GST_PLUGIN_PATH=$PWD/MSF_PLUGINS/linux-x86_64

# 列出 MSF 插件
gst-inspect-1.0 | grep msf

# 查看特定插件详情
gst-inspect-1.0 Yolov8Detection
```

你应该能看到类似以下的输出：

```
Yolov8Detection:  Yolov8Detection: YOLOv8 Object Detection
ImageFilterTest:  ImageFilterTest: Image Filter Test Element
```

## 运行第一个示例

### 示例 1: YOLOv8 目标检测

```bash
cd tests/yolov8_detection

# 运行测试脚本
./yolov8_detection_test.sh
```

该示例会：
1. 加载 YOLOv8 模型（`data/yolov8n_mps.torchscript`）
2. 处理测试视频（`data/test_fruit.mp4`）
3. 输出带检测框的视频（`yolov8_detection_output.mp4`）

### 示例 2: DeepSort 多目标追踪

```bash
cd tests/mp4_filter

# 运行 DeepSort 测试
./mp4_mps_deepsort.sh
```

该示例会：
1. 使用 YOLOv8 检测目标
2. 使用 OSNet 提取特征
3. 使用 DeepSort 追踪目标
4. 输出带追踪 ID 的视频（`deepsort_output.mp4`）

## 基本 GStreamer 管道

### 简单的视频测试

```bash
# 使用测试源生成视频并添加滤镜
GST_PLUGIN_PATH=./MSF_PLUGINS/darwin-arm64 \
gst-launch-1.0 \
    videotestsrc num-buffers=100 ! \
    video/x-raw,width=640,height=480 ! \
    ImageFilterTest threshold=128 ! \
    autovideosink
```

### YOLOv8 检测管道

```bash
# 对视频文件进行目标检测
GST_PLUGIN_PATH=./MSF_PLUGINS/darwin-arm64 \
gst-launch-1.0 \
    filesrc location=data/test_fruit.mp4 ! \
    decodebin ! \
    videoconvert ! \
    Yolov8Detection \
        model-path=data/yolov8n_mps.torchscript \
        confidence-threshold=0.5 \
        draw-detections=true ! \
    videoconvert ! \
    x264enc ! \
    mp4mux ! \
    filesink location=output.mp4
```

## 调试和日志

### 启用 GStreamer 调试日志

```bash
# 设置调试级别（0-9，数字越大越详细）
export GST_DEBUG=3

# 只查看特定插件的日志
export GST_DEBUG=Yolov8Detection:5

# 查看多个插件的日志
export GST_DEBUG=msffilters:4,Yolov8Detection:5

# 运行管道
gst-launch-1.0 ...
```

### 调试级别说明

| 级别 | 描述 |
|-----|------|
| 0 | 无输出 |
| 1 | ERROR - 错误信息 |
| 2 | WARNING - 警告信息 |
| 3 | FIXME - 需要修复的问题 |
| 4 | INFO - 一般信息 |
| 5 | DEBUG - 调试信息 |
| 6 | LOG - 详细日志 |
| 7 | TRACE - 跟踪信息 |

### 查看管道图

```bash
# 生成管道图（DOT 格式）
export GST_DEBUG_DUMP_DOT_DIR=./pipeline_graphs

# 运行管道
gst-launch-1.0 ... 

# 转换为 PNG（需要安装 graphviz）
dot -Tpng pipeline_graphs/*.dot -o pipeline.png
```

## 常见问题

### 问题 1: 找不到插件

**错误信息**：
```
WARNING: erroneous pipeline: no element "Yolov8Detection"
```

**解决方法**：
```bash
# 确保设置了正确的插件路径
export GST_PLUGIN_PATH=$PWD/MSF_PLUGINS/darwin-arm64

# 验证插件是否存在
ls -la $GST_PLUGIN_PATH/libgstmsffilters.dylib

# 重新扫描插件
gst-inspect-1.0 --gst-plugin-path=$GST_PLUGIN_PATH Yolov8Detection
```

### 问题 2: 模型文件找不到

**错误信息**：
```
Error: Model file not found: data/yolov8n_mps.torchscript
```

**解决方法**：
```bash
# 检查模型文件是否存在
ls -la data/*.torchscript

# 如果不存在，下载或生成模型
# （请参考项目文档中的模型准备说明）
```

### 问题 3: 构建失败

**错误信息**：
```
meson.build:X:Y: ERROR: Dependency "gstreamer-1.0" not found
```

**解决方法**：
```bash
# 确保安装了所有依赖
pkg-config --modversion gstreamer-1.0

# 如果未安装，重新安装 GStreamer
# macOS:
brew install gstreamer

# Linux:
sudo apt-get install libgstreamer1.0-dev
```

## 下一步

现在你已经成功搭建了 MSF 开发环境！接下来可以：

1. 阅读 [架构设计](/guide/architecture) 了解 MSF 的内部结构
2. 学习 [Hello MSF Filter 教程](/tutorial/hello-filter) 创建自己的插件
3. 查看 [API 参考](/api/) 了解详细的接口文档
4. 浏览 [示例](/examples/) 学习更多应用场景

如有任何问题，请查看 [常见问题](/faq/) 或提交 Issue。

