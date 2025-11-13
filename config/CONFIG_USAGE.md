# 配置系统使用说明

## 概述

本项目使用 Meson 原生的配置文件格式，支持通过 `--cross-file` 和 `--native-file` 选项指定不同平台的编译器工具链和构建配置。

## 配置文件格式

配置文件采用 Meson 标准的 `.ini` 格式，包含以下几个主要部分：

### [binaries] 部分
定义工具链中各种二进制工具的路径：
```ini
[binaries]
c = 'gcc'                    # C 编译器
cpp = 'g++'                  # C++ 编译器
ar = 'ar'                    # 静态库归档工具
strip = 'strip'              # 去除调试符号工具
pkgconfig = 'pkg-config'     # pkg-config 工具
```

### [properties] 部分
定义编译和链接参数：
```ini
[properties]
c_args = ['-O2', '-fPIC', '-Wall']              # C 编译器参数
cpp_args = ['-O2', '-fPIC', '-Wall', '-std=c++14']  # C++ 编译器参数
c_link_args = ['-lpthread', '-lm']              # C 链接器参数
cpp_link_args = ['-lpthread', '-lm']            # C++ 链接器参数
needs_exe_wrapper = true                        # 是否需要模拟器运行（交叉编译）
root = '/usr/aarch64-linux-gnu'                 # 目标系统根目录
```

### [host_machine] 部分（交叉编译专用）
描述目标平台属性：
```ini
[host_machine]
system = 'linux'           # 目标操作系统
cpu_family = 'aarch64'     # CPU 架构家族
cpu = 'cortex-a72'         # 具体 CPU 型号
endian = 'little'          # 字节序
```

### [built-in options] 部分
覆盖 Meson 内置构建选项：
```ini
[built-in options]
buildtype = 'release'      # 构建类型
warning_level = '1'        # 警告级别
b_pch = false             # 是否使用预编译头
```

## 支持的配置

### 本地编译配置

#### Linux 配置 (`linux.ini`)
```bash
meson setup builddir --native-file config/linux.ini
```

#### macOS 配置 (`darwin.ini`)
```bash
meson setup builddir --native-file config/darwin.ini
```

#### Windows 配置 (`windows.ini`)
```bash
meson setup builddir --native-file config/windows.ini
```

### 交叉编译配置

#### ARM64 Linux 交叉编译 (`cross-lin-aarch64.ini`)
```bash
meson setup builddir --cross-file config/cross-lin-aarch64.ini
```

## 使用方法

### 1. 本地编译
使用 `--native-file` 选项指定本地编译配置：
```bash
# 自动检测（使用系统默认）
meson setup builddir

# 指定 Linux 配置
meson setup builddir --native-file config/linux.ini

# 指定 macOS 配置
meson setup builddir --native-file config/darwin.ini

# 指定 Windows 配置
meson setup builddir --native-file config/windows.ini
```

### 2. 交叉编译
使用 `--cross-file` 选项指定交叉编译配置：
```bash
# ARM64 Linux 交叉编译
meson setup builddir --cross-file config/cross-lin-aarch64.ini
```

### 3. 编译项目
```bash
meson compile -C builddir
```

## 交叉编译环境准备

### ARM64 Linux 交叉编译

#### Ubuntu/Debian
```bash
sudo apt update
sudo apt install gcc-aarch64-linux-gnu g++-aarch64-linux-gnu
```

#### 验证工具链
```bash
aarch64-linux-gnu-gcc --version
aarch64-linux-gnu-g++ --version
```

## 配置文件示例

### Linux 配置 (`linux.ini`)
```ini
# Linux 本地编译配置 - Meson 原生格式
[binaries]
c = 'gcc'
cpp = 'g++'
ar = 'ar'
strip = 'strip'
pkgconfig = 'pkg-config'

[properties]
c_args = ['-O2', '-fPIC', '-Wall']
cpp_args = ['-O2', '-fPIC', '-Wall', '-std=c++14']
c_link_args = ['-lpthread', '-lm']
cpp_link_args = ['-lpthread', '-lm']

[built-in options]
buildtype = 'release'
warning_level = '1'
b_pch = false
```

### ARM64 交叉编译配置 (`cross-lin-aarch64.ini`)
```ini
# ARM64 Linux 交叉编译配置 - Meson 原生格式
[binaries]
c = 'aarch64-linux-gnu-gcc'
cpp = 'aarch64-linux-gnu-g++'
ar = 'aarch64-linux-gnu-ar'
strip = 'aarch64-linux-gnu-strip'
pkgconfig = 'aarch64-linux-gnu-pkg-config'

[properties]
c_args = ['-O2', '-fPIC', '-Wall', '--sysroot=/usr/aarch64-linux-gnu']
cpp_args = ['-O2', '-fPIC', '-Wall', '-std=c++14', '--sysroot=/usr/aarch64-linux-gnu']
c_link_args = ['--sysroot=/usr/aarch64-linux-gnu', '-lpthread', '-lm']
cpp_link_args = ['--sysroot=/usr/aarch64-linux-gnu', '-lpthread', '-lm']
needs_exe_wrapper = true
root = '/usr/aarch64-linux-gnu'

[host_machine]
system = 'linux'
cpu_family = 'aarch64'
cpu = 'cortex-a72'
endian = 'little'

[built-in options]
buildtype = 'release'
warning_level = '1'
b_pch = false
```

## 添加新配置

要添加新的平台配置：

1. 在 `config/` 目录下创建新的 `.ini` 文件
2. 按照 Meson 标准格式填写配置内容
3. 使用 `--cross-file` 或 `--native-file` 选项指定配置文件

## 优势

1. **Meson 原生支持**：直接使用 Meson 的标准配置格式
2. **简化维护**：无需额外的 Python 脚本和复杂的解析逻辑
3. **标准化**：遵循 Meson 官方推荐的配置方式
4. **工具链完整支持**：编译器在项目初始化时就正确设置
5. **交叉编译友好**：完整支持交叉编译的所有特性

## 故障排除

### 找不到交叉编译工具链
确保已安装对应的交叉编译工具链：
```bash
which aarch64-linux-gnu-gcc
```

### 依赖库找不到
对于交叉编译，确保目标架构的依赖库已安装：
```bash
# Ubuntu/Debian 安装 ARM64 版本的依赖
sudo apt install libgstreamer1.0-dev:arm64
```

### 配置文件格式错误
确保配置文件严格遵循 Meson 的 `.ini` 格式规范，特别注意：
- 字符串值需要用单引号包围
- 数组使用方括号语法
- 节名使用方括号包围