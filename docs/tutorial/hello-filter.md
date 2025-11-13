# Hello MSF Filter 教程

本教程将带你一步步创建你的第一个 MSF Filter 插件，实现一个在视频帧上显示 "HELLO MSF!" 文字的简单滤镜。

## 教程目标

创建一个名为 `hellomsf` 的 GStreamer Filter 元素，它能够：
- 接收视频流输入
- 在每一帧上添加 "HELLO MSF!" 文字
- 输出处理后的视频流

## 前置知识

开始之前，建议你了解：
- 基本的 C++ 编程
- GStreamer 的基本概念
- MSF 的项目结构

## 步骤 1: 创建处理器头文件

在 `source/filter/` 目录下创建 `hello_msf_processor.hpp`：

```cpp
// source/filter/hello_msf_processor.hpp
#ifndef __HELLO_MSF_PROCESSOR_HPP__
#define __HELLO_MSF_PROCESSOR_HPP__

#include "algorithm_processor.hpp"
#include <opencv2/opencv.hpp>
#include <string>

namespace msf {

/**
 * @brief Hello MSF 处理器
 * 
 * 在视频帧上绘制 "HELLO MSF!" 文字
 */
class HelloMsfProcessor : public IAlgorithmProcessor {
public:
    HelloMsfProcessor();
    virtual ~HelloMsfProcessor() = default;
    
    // 实现 IAlgorithmProcessor 接口
    GstFlowReturn ProcessFrame(GstVideoFrame& in_frame, GstVideoFrame& out_frame) override;
    void UpdateMeta(RsImageMeta& meta) override;
    bool SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info) override;
    
    // 属性系统接口
    PropertyDefinitions GetPropertyDefinitions() const override;
    bool SetProperty(const std::string& name, const PropertyValue& value) override;
    PropertyValue GetProperty(const std::string& name) const override;
    
private:
    // 可配置属性
    std::string text_;           // 要显示的文字
    int font_size_;              // 字体大小
    cv::Scalar text_color_;      // 文字颜色 (B, G, R)
    cv::Point text_position_;    // 文字位置
    
    // 视频信息
    int width_;
    int height_;
};

} // namespace msf

#endif // __HELLO_MSF_PROCESSOR_HPP__
```

### 代码说明

1. **继承 IAlgorithmProcessor**: 所有算法处理器都必须继承这个接口
2. **核心方法**:
   - `ProcessFrame()`: 处理每一帧视频
   - `UpdateMeta()`: 更新元数据
   - `SetInfo()`: 配置视频信息
3. **属性方法**: 用于属性注册和访问（后续章节会详细介绍）
4. **私有成员**: 存储可配置的参数和内部状态

## 步骤 2: 实现处理器

创建 `source/filter/hello_msf_processor.cpp`：

```cpp
// source/filter/hello_msf_processor.cpp
#include "hello_msf_processor.hpp"
#include "algorithm_element.hpp"
#include "algorithm_factory.hpp"
#include <gst/gst.h>
#include <opencv2/opencv.hpp>

// 使用宏注册 GStreamer 元素
DEFINE_GST_ALGORITHM_ELEMENT(
    msf::HelloMsfProcessor,      // 处理器类
    "hellomsf",                   // 算法类型名（用于工厂创建）
    HelloMsf,                     // GStreamer 元素类名
    hello_msf,                    // 小写元素名（函数前缀）
    HELLO_MSF,                    // 大写元素名（宏定义）
    "Hello MSF Filter",           // 显示名称
    "Filter/Video/Effect",        // 分类
    "Draw 'HELLO MSF!' text on video frames",  // 描述
    "MSF Project"                 // 作者
);

namespace msf {

// 构造函数
HelloMsfProcessor::HelloMsfProcessor()
    : text_("HELLO MSF!")
    , font_size_(2)
    , text_color_(0, 255, 0)     // 绿色 (B, G, R)
    , text_position_(50, 100)
    , width_(0)
    , height_(0)
{
    GST_DEBUG("HelloMsfProcessor created");
}

// 处理视频帧
GstFlowReturn HelloMsfProcessor::ProcessFrame(
    GstVideoFrame& in_frame,
    GstVideoFrame& out_frame)
{
    // 获取输入帧数据
    guint8* in_data = (guint8*)GST_VIDEO_FRAME_PLANE_DATA(&in_frame, 0);
    guint8* out_data = (guint8*)GST_VIDEO_FRAME_PLANE_DATA(&out_frame, 0);
    gint in_stride = GST_VIDEO_FRAME_PLANE_STRIDE(&in_frame, 0);
    gint out_stride = GST_VIDEO_FRAME_PLANE_STRIDE(&out_frame, 0);
    gint width = GST_VIDEO_FRAME_WIDTH(&in_frame);
    gint height = GST_VIDEO_FRAME_HEIGHT(&in_frame);
    GstVideoFormat format = GST_VIDEO_FRAME_FORMAT(&in_frame);
    
    // 创建 OpenCV Mat（使用输入数据）
    cv::Mat in_mat;
    if (format == GST_VIDEO_FORMAT_RGB) {
        in_mat = cv::Mat(height, width, CV_8UC3, in_data, in_stride);
    } else if (format == GST_VIDEO_FORMAT_BGR) {
        in_mat = cv::Mat(height, width, CV_8UC3, in_data, in_stride);
    } else {
        GST_ERROR("Unsupported video format: %d", format);
        return GST_FLOW_ERROR;
    }
    
    // 创建输出 Mat
    cv::Mat out_mat(height, width, CV_8UC3, out_data, out_stride);
    
    // 复制输入到输出
    in_mat.copyTo(out_mat);
    
    // 在图像上绘制文字
    cv::putText(
        out_mat,                     // 目标图像
        text_,                       // 文字内容
        text_position_,              // 位置
        cv::FONT_HERSHEY_SIMPLEX,   // 字体
        font_size_,                  // 字体大小
        text_color_,                 // 颜色
        3,                           // 粗细
        cv::LINE_AA                  // 抗锯齿
    );
    
    GST_LOG("Processed frame: %dx%d", width, height);
    
    return GST_FLOW_OK;
}

// 更新元数据
void HelloMsfProcessor::UpdateMeta(RsImageMeta& meta)
{
    // 可以在这里更新元数据
    meta.sensor_name = "HelloMSF";
    GST_DEBUG("Updated metadata");
}

// 设置视频信息
bool HelloMsfProcessor::SetInfo(GstVideoInfo& in_info, GstVideoInfo& out_info)
{
    width_ = GST_VIDEO_INFO_WIDTH(&in_info);
    height_ = GST_VIDEO_INFO_HEIGHT(&in_info);
    
    GST_INFO("Video info set: %dx%d", width_, height_);
    
    // 更新文字位置（居中偏上）
    text_position_.x = width_ / 4;
    text_position_.y = height_ / 4;
    
    return true;
}

// 获取属性定义
PropertyDefinitions HelloMsfProcessor::GetPropertyDefinitions() const
{
    // 暂时返回空列表（属性系统在下一个教程中介绍）
    return PropertyDefinitions();
}

// 设置属性
bool HelloMsfProcessor::SetProperty(const std::string& name, const PropertyValue& value)
{
    // 属性设置（暂时为空）
    return false;
}

// 获取属性
PropertyValue HelloMsfProcessor::GetProperty(const std::string& name) const
{
    // 属性获取（暂时返回默认值）
    return PropertyValue();
}

} // namespace msf
```

### 代码详解

#### 1. 宏注册

```cpp
DEFINE_GST_ALGORITHM_ELEMENT(
    msf::HelloMsfProcessor,      // 处理器类
    "hellomsf",                   // 算法类型名
    HelloMsf,                     // GStreamer 元素类名
    hello_msf,                    // 小写元素名
    HELLO_MSF,                    // 大写元素名
    "Hello MSF Filter",           // 显示名称
    "Filter/Video/Effect",        // 分类
    "Draw 'HELLO MSF!' text on video frames",
    "MSF Project"
);
```

这个宏会自动生成：
- GStreamer 元素类型定义
- 元素注册代码
- 算法工厂注册
- 属性系统集成

**无需手动编写任何 GObject 样板代码！**

#### 2. ProcessFrame 方法

这是核心处理逻辑：

1. **获取输入数据**: 从 `GstVideoFrame` 提取原始像素数据
2. **创建 OpenCV Mat**: 包装 GStreamer 数据为 OpenCV 格式
3. **图像处理**: 使用 `cv::putText()` 绘制文字
4. **返回结果**: 返回 `GST_FLOW_OK` 表示成功

#### 3. SetInfo 方法

在管道协商阶段被调用，用于：
- 获取视频尺寸
- 初始化内部状态
- 计算文字位置

## 步骤 3: 更新构建配置

编辑 `source/filter/meson.build`，添加新的源文件：

```meson
# source/filter/meson.build

# ...现有代码...

# 添加 Hello MSF Processor
processor_sources += files([
    'hello_msf_processor.cpp'
])

# ...剩余代码...
```

## 步骤 4: 编译和安装

```bash
# 重新构建项目
./build.sh rebuild

# 或者分步执行
./build.sh setup --wipe
./build.sh compile
./build.sh install
```

编译成功后，插件会被安装到 `MSF_PLUGINS/darwin-arm64/` 目录。

## 步骤 5: 验证插件

### 检查插件是否加载

```bash
# 设置插件路径
export GST_PLUGIN_PATH=$PWD/MSF_PLUGINS/darwin-arm64

# 列出所有插件
gst-inspect-1.0 | grep hello

# 应该看到：
# hellomsf:  hellomsf: Hello MSF Filter
```

### 查看元素详情

```bash
gst-inspect-1.0 hellomsf
```

输出示例：

```
Plugin Details:
  Name                     msffilters
  Description              MSF Algorithm Filter Elements
  Filename                 /path/to/MSF_PLUGINS/darwin-arm64/libgstmsffilters.dylib
  Version                  1.0.0
  License                  MIT
  Source module            MSF
  Binary package           MSF
  Origin URL               https://github.com/...

  hellomsf: Hello MSF Filter

    Factory Details:
      Rank                     none (0)
      Long-name                Hello MSF Filter
      Klass                    Filter/Video/Effect
      Description              Draw 'HELLO MSF!' text on video frames
      Author                   MSF Project

    Pad Templates:
      SRC template: 'src'
        Availability: Always
        Capabilities:
          video/x-raw
                 format: { RGB, BGR }
      
      SINK template: 'sink'
        Availability: Always
        Capabilities:
          video/x-raw
                 format: { RGB, BGR }
```

## 步骤 6: 测试插件

### 测试 1: 使用测试源

```bash
GST_PLUGIN_PATH=$PWD/MSF_PLUGINS/darwin-arm64 \
gst-launch-1.0 \
    videotestsrc num-buffers=100 ! \
    video/x-raw,format=RGB,width=640,height=480 ! \
    hellomsf ! \
    videoconvert ! \
    autovideosink
```

你应该看到一个测试视频窗口，上面显示 "HELLO MSF!" 文字。

### 测试 2: 处理视频文件

```bash
GST_PLUGIN_PATH=$PWD/MSF_PLUGINS/darwin-arm64 \
gst-launch-1.0 \
    filesrc location=data/test_fruit.mp4 ! \
    decodebin ! \
    videoconvert ! \
    hellomsf ! \
    videoconvert ! \
    x264enc ! \
    mp4mux ! \
    filesink location=hello_msf_output.mp4
```

### 测试 3: 使用调试日志

```bash
export GST_DEBUG=hellomsf:5,msffilters:4

GST_PLUGIN_PATH=$PWD/MSF_PLUGINS/darwin-arm64 \
gst-launch-1.0 \
    videotestsrc num-buffers=10 ! \
    video/x-raw,format=RGB ! \
    hellomsf ! \
    fakesink
```

你会看到详细的调试日志：

```
0:00:00.123 DEBUG hellomsf: HelloMsfProcessor created
0:00:00.234 INFO  hellomsf: Video info set: 320x240
0:00:00.345 LOG   hellomsf: Processed frame: 320x240
...
```

## 步骤 7: 创建测试脚本

在 `tests/hello_msf/` 创建测试脚本：

```bash
#!/bin/bash
# tests/hello_msf/hello_msf_test.sh

set -e

# 项目根目录
PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJECT_ROOT"

# 设置插件路径
export GST_PLUGIN_PATH=$PROJECT_ROOT/MSF_PLUGINS/darwin-arm64

# 检查插件是否存在
if ! gst-inspect-1.0 hellomsf > /dev/null 2>&1; then
    echo "Error: hellomsf element not found"
    exit 1
fi

echo "[INFO] Testing Hello MSF Filter..."

# 运行测试管道
gst-launch-1.0 \
    videotestsrc num-buffers=100 pattern=smpte ! \
    video/x-raw,format=RGB,width=640,height=480,framerate=30/1 ! \
    hellomsf ! \
    videoconvert ! \
    x264enc ! \
    mp4mux ! \
    filesink location=hello_msf_output.mp4

echo "[SUCCESS] Output saved to: hello_msf_output.mp4"
```

添加执行权限并运行：

```bash
chmod +x tests/hello_msf/hello_msf_test.sh
./tests/hello_msf/hello_msf_test.sh
```

## 核心概念解析

### GStreamer 管道

```plantuml
@startuml
!theme plain

rectangle "Source\n(videotestsrc)" as src #lightblue
rectangle "Capsfilter\n(video/x-raw)" as caps #lightyellow
rectangle "Hello MSF\n(hellomsf)" as hello #lightgreen
rectangle "Sink\n(autovideosink)" as sink #lightpink

src -right-> caps : 生成测试视频
caps -right-> hello : RGB 格式
hello -right-> sink : 添加文字后

note bottom of hello
  ProcessFrame() 在这里被调用
  处理每一帧视频
end note

@enduml
```

### 算法处理器类图

```plantuml
@startuml

!define GSTREAMER_COLOR #E6F3FF
!define MSF_COLOR #FFE6E6
!define CPP_MODULE_COLOR #FFEFD5

package "GStreamer Core" GSTREAMER_COLOR {
    class GstVideoFilter << (C,white) C Struct >> {
        +transform_frame()
        +set_info()
    }
}

package "MSF Algorithm Plugin" MSF_COLOR {
    class AlgorithmElement <<(C,white) C GObject>> {
        +transform_frame()
        +set_info()
    }
}

package "C++ Implementation" CPP_MODULE_COLOR {
    interface IAlgorithmProcessor << Interface >> {
        + {abstract} ProcessFrame(in, out): GstFlowReturn
        + {abstract} UpdateMeta(meta): void
        + {abstract} SetInfo(in, out): bool
        + {abstract} GetPropertyDefinitions(): PropertyDefinitions
    }
    
    class HelloMsfProcessor << Concrete >> {
        - text_: string
        - font_size_: int
        - text_color_: cv::Scalar
        - text_position_: cv::Point
        --
        + ProcessFrame(in, out): GstFlowReturn
        + UpdateMeta(meta): void
        + SetInfo(in, out): bool
        + GetPropertyDefinitions(): PropertyDefinitions
    }
}

GstVideoFilter <|-- AlgorithmElement : extends
AlgorithmElement o-- IAlgorithmProcessor : owns
IAlgorithmProcessor <|.. HelloMsfProcessor : implements

note right of HelloMsfProcessor
  使用 DEFINE_GST_ALGORITHM_ELEMENT
  宏自动注册到 GStreamer
end note

@enduml
```

### ProcessFrame 流程

```plantuml
@startuml
!theme plain

start

:GStreamer 调用 transform_frame();

:AlgorithmElement 映射 GstBuffer 到 GstVideoFrame;

:调用 processor->ProcessFrame(in, out);

partition HelloMsfProcessor {
    :提取输入帧数据;
    :创建 OpenCV Mat;
    :复制输入到输出;
    :绘制 "HELLO MSF!" 文字;
}

:返回 GST_FLOW_OK;

:AlgorithmElement 解除映射;

:GStreamer 传递 Buffer 到下一个元素;

stop

@enduml
```

## 常见问题

### 问题 1: 插件未找到

**错误信息：**
```
WARNING: erroneous pipeline: no element "hellomsf"
```

**解决方法：**

```bash
# 确认插件已安装
ls -la MSF_PLUGINS/darwin-arm64/libgstmsffilters.dylib

# 设置插件路径
export GST_PLUGIN_PATH=$PWD/MSF_PLUGINS/darwin-arm64

# 清除 GStreamer 缓存
rm -rf ~/.cache/gstreamer-1.0/

# 重新检查
gst-inspect-1.0 hellomsf
```

### 问题 2: 视频格式不支持

**错误信息：**
```
ERROR: Unsupported video format: X
```

**解决方法：**

确保在管道中指定支持的格式：

```bash
gst-launch-1.0 \
    videotestsrc ! \
    video/x-raw,format=RGB ! \  # 明确指定 RGB 格式
    hellomsf ! \
    ...
```

### 问题 3: 文字显示位置不对

修改 `HelloMsfProcessor::SetInfo()` 中的位置计算：

```cpp
// 调整文字位置
text_position_.x = width_ / 2;   // 水平居中
text_position_.y = height_ / 2;  // 垂直居中
```

## 下一步

恭喜！你已经创建了第一个 MSF Filter 插件。接下来可以：

1. **添加更多功能**:
   - 支持更多视频格式
   - 添加动画效果
   - 支持多行文字

2. **学习属性系统**: 查看 [属性系统开发](/tutorial/algorithm-processor) 教程，学习如何添加可配置属性

3. **了解高级特性**: 阅读 [插件开发指南](/development/plugin-system) 了解更多高级功能

4. **查看实际案例**: 研究 [YOLOv8 检测示例](/examples/yolov8-detection) 学习复杂算法的实现

## 完整代码

完整代码可以在项目仓库中找到：
- `source/filter/hello_msf_processor.hpp`
- `source/filter/hello_msf_processor.cpp`
- `tests/hello_msf/hello_msf_test.sh`

## 小结

本教程展示了 MSF 框架的强大之处：

- ✅ **极简开发**: 只需实现核心算法逻辑
- ✅ **自动注册**: 使用宏自动完成所有样板代码
- ✅ **类型安全**: C++ 编译时检查
- ✅ **易于测试**: 标准 GStreamer 管道即可测试

开发一个新的 Filter 插件从未如此简单！

