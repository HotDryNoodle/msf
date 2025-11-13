# GStreamer 管道示例

本文档提供常用的 GStreamer 管道配置示例。

## 基础管道

### 测试源到屏幕

```bash
gst-launch-1.0 \
    videotestsrc ! \
    autovideosink
```

### 文件到文件

```bash
gst-launch-1.0 \
    filesrc location=input.mp4 ! \
    decodebin ! \
    videoconvert ! \
    x264enc ! \
    mp4mux ! \
    filesink location=output.mp4
```

## MSF 插件管道

### 使用 Hello MSF Filter

```bash
GST_PLUGIN_PATH=./MSF_PLUGINS/darwin-arm64 \
gst-launch-1.0 \
    videotestsrc ! \
    videoconvert ! \
    hellomsf ! \
    autovideosink
```

### YOLOv8 检测

```bash
GST_PLUGIN_PATH=./MSF_PLUGINS/darwin-arm64 \
gst-launch-1.0 \
    filesrc location=video.mp4 ! \
    decodebin ! \
    videoconvert ! \
    yolov8detection model-path=model.pt ! \
    videoconvert ! \
    autovideosink
```

### 检测 + 追踪

```bash
GST_PLUGIN_PATH=./MSF_PLUGINS/darwin-arm64 \
gst-launch-1.0 \
    filesrc location=video.mp4 ! \
    decodebin ! \
    videoconvert ! \
    deepsorttracking \
        detect-model-path=yolov8.pt \
        feature-model-path=osnet.pt ! \
    videoconvert ! \
    x264enc ! \
    mp4mux ! \
    filesink location=tracked.mp4
```

## 高级管道

### 多视频源合成

```bash
gst-launch-1.0 \
    compositor name=mix ! videoconvert ! autovideosink \
    videotestsrc ! video/x-raw,width=320,height=240 ! mix.sink_0 \
    videotestsrc pattern=ball ! video/x-raw,width=320,height=240 ! mix.sink_1
```

### 视频叠加文字

```bash
gst-launch-1.0 \
    videotestsrc ! \
    textoverlay text="MSF Framework" font-desc="Sans 32" ! \
    autovideosink
```

## 更多示例

参考 `tests/` 目录下的各种测试脚本。

> **注**: 更多管道示例正在整理中。

