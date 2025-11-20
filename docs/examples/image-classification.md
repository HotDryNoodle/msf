# 图片分类管道示例文档

## 1. 简介

本文档介绍如何使用 MSF 框架搭建一个完整的图片分类处理管道。该管道实现从目录读取图片，经过 AI 模型分类，最后将图片按照分类结果归档到相应目录的功能。

## 2. 管道架构

### 2.1 整体结构 (PlantUML)

```plantuml
@startuml
!theme aws-orange

package "Source Plugin (msfsrc)" {
    [ImgScanSrc] as src
    note bottom of src
      遍历指定目录
      读取图片文件
      生成 ImageDirMeta
    end note
}

package "Filter Plugin (msffilters)" {
    [ImgClassifier] as filter
    note bottom of filter
      加载 TorchScript 模型
      执行图片分类
      生成 ClassificationMeta
    end note
}

package "Sink Plugin (msfsinks)" {
    [ClassFileSink] as sink
    note bottom of sink
      读取 Meta 信息
      将图片拷贝到分类目录
      支持保留相对路径
    end note
}

database "输入目录" as input_dir
database "输出目录" as output_dir
file "Model" as model

input_dir --> src : 读取图片
src -right-> filter : GstBuffer + ImageDirMeta
model .down.> filter : 加载
filter -right-> sink : GstBuffer + ImageDirMeta + ClassificationMeta
sink --> output_dir : 归档图片

@enduml
```

### 2.2 组件说明

#### 2.2.1 Source: ImgScanSrc (插件: msfsrc, 元素名: ImgScanSrc)

负责遍历文件系统，读取图片数据。

*   **属性**:
    *   `directory`: 待扫描的根目录路径。
    *   `recursive`: 是否递归扫描子目录 (Boolean)。
    *   `extensions`: 支持的文件扩展名列表 (如 "jpg,png,jpeg")。
*   **输出 Meta**: `ImageDirMeta` (包含文件路径、宽、高、格式)。

#### 2.2.2 Filter: ImgClassifier (插件: msffilters, 元素名: ImgClassifier)

负责对输入图片进行 AI 分类推理。

*   **属性**:
    *   `model-path`: TorchScript 模型文件路径。
    *   `labels-file`: 类别标签文件路径 (每行一个标签)。
    *   `input-size`: 模型输入尺寸 (如 224)。
    *   `use-mps`: 是否使用 MPS 加速 (macOS)。
*   **输入 Meta**: `ImageDirMeta` (可选，用于透传)。
*   **输出 Meta**: `ClassificationMeta` (包含类别ID、标签、置信度)。

#### 2.2.3 Sink: ClassFileSink (插件: msfsinks, 元素名: ClassFileSink)

负责根据分类结果输出图片。

*   **属性**:
    *   `output-directory`: 输出根目录。
    *   `preserve-path`: 是否保留原文件的相对路径结构 (Boolean)。
*   **输入 Meta**:
    *   `ImageDirMeta`: 获取原文件路径。
    *   `ClassificationMeta`: 获取分类结果。

## 3. 运行示例

### 3.1 准备工作

确保已有训练好的 TorchScript 分类模型 (如 ResNet/MobileNet) 和标签文件。

### 3.2 命令行运行

```bash
gst-launch-1.0 \
    ImgScanSrc directory=./data/images recursive=true extensions=jpg,png ! \
    videoconvert ! \
    ImgClassifier model-path=./data/mobilenet_v2.torchscript labels-file=./data/imagenet_labels.txt ! \
    ClassFileSink output-directory=./output_classes preserve-path=true
```

### 3.3 预期结果

在 `output_classes` 目录下，会根据类别 ID 生成子目录 (如 `0`, `1`, `2`...)，图片将被拷贝到对应的类别目录中。如果开启 `preserve-path`，则在类别目录下保留原有的目录结构。

