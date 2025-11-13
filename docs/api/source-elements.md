# Source Elements API

Source Elements 负责从各种数据源读取数据。

## BinFileSrc

从文件系统读取遥感影像文件。

### 主要属性

- `location`: 文件路径
- `frame-lines`: 每帧行数
- `stride-line`: 跨行数

### 使用示例

```bash
gst-launch-1.0 \
    binfilesrc location=image.dat frame-lines=512 ! \
    ...
```

详见 [架构设计](/guide/architecture) 中的"Source Elements"部分。

> **注**: 完整 API 文档正在编写中。

