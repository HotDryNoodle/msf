# 测试脚本编写

本文档介绍如何为 MSF 插件编写测试脚本。

## 测试框架

MSF 使用 GStreamer 管道进行集成测试。

## 基本测试脚本

```bash
#!/bin/bash
set -e

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
export GST_PLUGIN_PATH=$PROJECT_ROOT/MSF_PLUGINS/darwin-arm64

# 检查插件
if ! gst-inspect-1.0 myplugin > /dev/null 2>&1; then
    echo "Error: plugin not found"
    exit 1
fi

# 运行测试
gst-launch-1.0 \
    videotestsrc num-buffers=100 ! \
    myplugin ! \
    fakesink
    
echo "Test passed"
```

## 示例参考

- [YOLOv8 测试脚本](/examples/yolov8-detection)
- [Hello MSF 测试](/tutorial/hello-filter)

> **注**: 完整文档正在编写中。

