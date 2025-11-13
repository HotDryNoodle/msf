# GStreamer 集成指南

本文档介绍 MSF 如何与 GStreamer 集成。

## GStreamer 基础

### 核心概念

- **Element**: 管道中的处理单元
- **Pad**: 元素的输入/输出接口
- **Caps**: 媒体格式协商
- **Buffer**: 数据容器

### 元素继承关系

```
GstElement
  └── GstBaseTransform
        └── GstVideoFilter
              └── AlgorithmElement (MSF)
```

## MSF 集成层

MSF 通过以下方式集成 GStreamer：

1. **AlgorithmElement**: C 语言的 GObject 类
2. **IAlgorithmProcessor**: C++ 接口
3. **宏系统**: 自动生成样板代码

详见 [架构设计](/guide/architecture) 文档。

## 相关文档

- [Hello MSF Filter](/tutorial/hello-filter)
- [属性系统](/development/property-system)
- [GStreamer 官方文档](https://gstreamer.freedesktop.org/documentation/)

> **注**: 完整文档正在编写中。

