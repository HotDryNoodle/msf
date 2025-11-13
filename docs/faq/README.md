# 常见问题 (FAQ)

## 构建相关

### Q: 找不到 GStreamer 依赖

**问题：**
```
ERROR: Dependency "gstreamer-1.0" not found
```

**解决方法：**

```bash
# macOS
brew install gstreamer gst-plugins-base

# Ubuntu/Debian
sudo apt-get install libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev

# 验证安装
pkg-config --modversion gstreamer-1.0
```

### Q: Meson 版本太旧

**问题：**
```
ERROR: Meson version is X.X.X but project requires >= 1.6.0
```

**解决方法：**

```bash
# 升级 Meson
pip3 install --upgrade meson

# 或使用包管理器
brew upgrade meson  # macOS
sudo apt-get install meson  # Linux
```

### Q: 编译失败 - 找不到 OpenCV

**问题：**
```
Package 'opencv4' not found
```

**解决方法：**

```bash
# macOS
brew install opencv

# Ubuntu/Debian
sudo apt-get install libopencv-dev

# 验证
pkg-config --modversion opencv4
```

### Q: 交叉编译工具链找不到

**问题：**
```
Program 'aarch64-linux-gnu-gcc' not found
```

**解决方法：**

```bash
# Ubuntu/Debian
sudo apt-get install gcc-aarch64-linux-gnu g++-aarch64-linux-gnu

# 验证
which aarch64-linux-gnu-gcc
```

## 运行时问题

### Q: 插件未找到

**问题：**
```
WARNING: erroneous pipeline: no element "yolov8detection"
```

**解决方法：**

```bash
# 1. 确认插件已安装
ls MSF_PLUGINS/darwin-arm64/libgstmsffilters.dylib

# 2. 设置插件路径
export GST_PLUGIN_PATH=$PWD/MSF_PLUGINS/darwin-arm64

# 3. 清除 GStreamer 缓存
rm -rf ~/.cache/gstreamer-1.0/

# 4. 重新扫描
gst-inspect-1.0 yolov8detection
```

### Q: 模型文件找不到

**问题：**
```
Error: Model file not found: data/yolov8n_mps.torchscript
```

**解决方法：**

```bash
# 1. 检查文件是否存在
ls -la data/yolov8n_mps.torchscript

# 2. 使用绝对路径
model-path=/absolute/path/to/model.torchscript

# 3. 检查文件权限
chmod 644 data/yolov8n_mps.torchscript
```

### Q: 视频格式不支持

**问题：**
```
ERROR: Unsupported video format: XXXX
```

**解决方法：**

在管道中添加 `videoconvert`：

```bash
gst-launch-1.0 \
    filesrc location=input.mp4 ! \
    decodebin ! \
    videoconvert ! \  # 确保格式转换
    yolov8detection ! \
    videoconvert ! \  # 再次转换以适应输出
    autovideosink
```

### Q: 管道卡住不动

**问题：**
管道启动后没有输出，也不报错。

**解决方法：**

```bash
# 1. 启用调试日志
export GST_DEBUG=3

# 2. 检查是否缺少插件
gst-inspect-1.0 | grep -i decoder

# 3. 添加 queue 元素
gst-launch-1.0 \
    filesrc ! decodebin ! queue ! videoconvert ! ...
```

## 性能问题

### Q: 处理速度太慢

**解决方法：**

1. **降低输入分辨率**：
```bash
yolov8detection input-size=416  # 默认640
```

2. **使用更小的模型**：
```bash
# yolov8n (nano) - 最快
# yolov8s (small)
# yolov8m (medium)
# yolov8l (large) - 最慢
```

3. **启用硬件加速**：
```bash
yolov8detection use-mps=true  # macOS
```

4. **调整帧率**：
```bash
videorate ! video/x-raw,framerate=15/1 ! ...
```

### Q: 内存占用过高

**解决方法：**

1. **限制缓冲区大小**：
```bash
queue max-size-buffers=10 ! ...
```

2. **使用更小的模型**

3. **降低输入分辨率**

### Q: CPU 占用率100%

**原因：**
可能未启用硬件加速或硬件加速不可用。

**解决方法：**

```bash
# 检查是否使用硬件加速
export GST_DEBUG=yolov8detection:4

# 确保启用 MPS (macOS)
use-mps=true

# 或降低处理负载
input-size=416
```

## 属性配置问题

### Q: 设置属性不生效

**问题：**
设置了属性但似乎没有效果。

**解决方法：**

1. **检查属性名称是否正确**：
```bash
# 查看所有属性
gst-inspect-1.0 yolov8detection
```

2. **确认属性类型匹配**：
```bash
# ❌ 错误
confidence-threshold="0.5"  # 字符串

# ✅ 正确
confidence-threshold=0.5  # 浮点数
```

3. **检查是否在正确的元素上设置**：
```bash
# 属性应该设置在对应的元素上
yolov8detection model-path=... ! ...
```

### Q: 如何查看当前属性值

**方法 1：使用 gst-launch 的 -v 选项**

```bash
gst-launch-1.0 -v ... yolov8detection model-path=test.pt ...
```

**方法 2：在代码中查询**

```c
gchar *model_path;
g_object_get(element, "model-path", &model_path, NULL);
g_print("Current model path: %s\n", model_path);
g_free(model_path);
```

## 调试技巧

### 启用调试日志

```bash
# 所有日志
export GST_DEBUG=5

# 特定插件
export GST_DEBUG=yolov8detection:5

# 多个插件
export GST_DEBUG=msffilters:4,yolov8detection:5

# 日志级别：
# 0: 无
# 1: ERROR
# 2: WARNING
# 3: FIXME
# 4: INFO
# 5: DEBUG
# 6: LOG
# 7: TRACE
```

### 生成管道图

```bash
# 设置输出目录
export GST_DEBUG_DUMP_DOT_DIR=./pipeline_graphs

# 运行管道
gst-launch-1.0 ...

# 转换为图片（需要 graphviz）
dot -Tpng pipeline_graphs/*.dot -o pipeline.png
```

### 使用 gst-inspect

```bash
# 查看元素详情
gst-inspect-1.0 yolov8detection

# 查看所有插件
gst-inspect-1.0 | grep msf

# 查看特定插件包
gst-inspect-1.0 --plugin msffilters
```

## 开发问题

### Q: 如何添加新的 Filter

**步骤：**

1. 创建处理器类（继承 `IAlgorithmProcessor`）
2. 使用 `DEFINE_GST_ALGORITHM_ELEMENT` 宏注册
3. 更新 `source/filter/meson.build`
4. 重新编译

详见 [Hello MSF Filter 教程](/tutorial/hello-filter)。

### Q: 如何调试自己的插件

**方法：**

```bash
# 1. 启用调试日志
export GST_DEBUG=myplugin:5

# 2. 在代码中添加日志
GST_DEBUG("Processing frame");
GST_INFO("Parameter value: %d", value);
GST_WARNING("Potential issue");
GST_ERROR("Critical error");

# 3. 使用 GDB/LLDB
lldb gst-launch-1.0
(lldb) run videotestsrc ! myplugin ! fakesink
```

### Q: 属性系统如何工作

详见 [属性系统文档](/development/property-system)。

## macOS 特定问题

### Q: MPS 加速不工作

**检查：**

1. 是否是 M1/M2 Mac
2. PyTorch 是否支持 MPS
3. 查看日志确认设备类型

```bash
export GST_DEBUG=yolov8detection:4
# 查找 "Using MPS device" 或 "Using CPU device"
```

### Q: 权限问题

**问题：**
```
Permission denied: ...
```

**解决方法：**

```bash
# 确保有执行权限
chmod +x build.sh
chmod +x tests/**/*.sh

# 检查文件所有权
ls -la MSF_PLUGINS/
```

## Linux 特定问题

### Q: 交叉编译的库找不到

**解决方法：**

```bash
# 设置 PKG_CONFIG_PATH
export PKG_CONFIG_PATH=/usr/lib/aarch64-linux-gnu/pkgconfig

# 验证
aarch64-linux-gnu-pkg-config --modversion gstreamer-1.0
```

### Q: 运行时找不到共享库

**解决方法：**

```bash
# 设置 LD_LIBRARY_PATH
export LD_LIBRARY_PATH=/usr/local/lib:$LD_LIBRARY_PATH

# 或使用 ldconfig
sudo ldconfig
```

## 获取帮助

如果以上方法都无法解决问题：

1. **查看完整文档**：浏览 [完整文档](/)
2. **查看示例**：参考 [示例代码](/examples/)
3. **提交 Issue**：在项目仓库提交详细的问题描述
4. **查看日志**：提供完整的错误日志和调试信息

