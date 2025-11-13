# MSF Plugin Test Suite

这个目录包含了用于测试 MSF 插件的测试脚本，特别是 `binfilesrc` 和 `imagefiltertest` 插件。

## 文件说明

- `test.sh` - 主要的测试脚本（包含所有插件的测试）
- `test_binfilesrc_display.sh` - 专门测试 binfilesrc 显示功能的脚本
- `test_binfilesrc_simple.sh` - 简单测试 binfilesrc 参数配置的脚本
- `README.md` - 本说明文件

## 前置要求

1. **GStreamer 开发工具**
   ```bash
   # macOS (使用 Homebrew)
   brew install gstreamer gst-plugins-base gst-plugins-good gst-plugins-bad gst-plugins-ugly
   
   # Ubuntu/Debian
   sudo apt-get install gstreamer1.0-tools gstreamer1.0-plugins-base gstreamer1.0-plugins-good
   ```

2. **项目已编译**
   ```bash
   cd /path/to/msf
   ninja -C builddir
   ```

3. **数据文件存在**
   - 确保 `data/20250404142111_A1_0.dat` 文件存在

## 使用方法

### 运行完整测试套件

```bash
cd tests/binsrc_filtertest
./test.sh
```

### 专门测试 binfilesrc 显示功能

```bash
cd tests/binsrc_filtertest
./test_binfilesrc_display.sh
```

### 测试 binfilesrc 参数配置

```bash
cd tests/binsrc_filtertest
./test_binfilesrc_simple.sh
```

### 手动运行特定测试

```bash
# 设置环境变量
export GST_PLUGIN_PATH="/path/to/msf/builddir/source/filter:/path/to/msf/builddir/source/src:$GST_PLUGIN_PATH"

# 测试插件加载
gst-inspect-1.0 imagefiltertest
gst-inspect-1.0 binfilesrc

# 测试简单管道
gst-launch-1.0 binfilesrc location=data/20250404142111_A1_0.dat ! imagefiltertest threshold-value=128 ! fakesink

# 测试完整管道（带显示）
gst-launch-1.0 binfilesrc location=data/20250404142111_A1_0.dat ! imagefiltertest threshold-value=128 ! autovideosink
```

## 测试内容

测试脚本会自动执行以下测试：

1. **插件加载测试** - 验证插件是否能正确加载
2. **插件信息显示** - 显示插件的基本信息
3. **简单管道测试** - 测试基本的管道连接
4. **阈值参数测试** - 测试不同的阈值设置（64, 128, 192）
5. **视频格式测试** - 测试不同的视频格式（GRAY8, GRAY16_LE）
6. **完整管道测试** - 可选的带显示器的完整测试

## 环境变量

脚本会自动设置以下环境变量：

- `GST_PLUGIN_PATH` - 指向编译后的插件目录
- `GST_DEBUG` - 设置调试级别为 imagefiltertest:3,binfilesrc:3

## 故障排除

### 常见问题

1. **插件未找到**
   - 确保已运行 `ninja -C builddir`
   - 检查 `GST_PLUGIN_PATH` 是否正确设置

2. **数据文件未找到**
   - 确保 `data/20250404142111_A1_0.dat` 文件存在
   - 检查文件路径是否正确

3. **GStreamer 工具未安装**
   - 安装 GStreamer 开发工具包
   - 确保 `gst-launch-1.0` 和 `gst-inspect-1.0` 可用

### 调试模式

要启用更详细的调试输出，可以修改脚本中的 `GST_DEBUG` 变量：

```bash
export GST_DEBUG="imagefiltertest:5,binfilesrc:5"
```

## 输出说明

- `[INFO]` - 一般信息
- `[SUCCESS]` - 成功信息
- `[WARNING]` - 警告信息
- `[ERROR]` - 错误信息

## 许可证

Copyright (C) 2024 MSF Project
