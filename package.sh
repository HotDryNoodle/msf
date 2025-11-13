#!/bin/bash

# MSF 项目打包脚本
# 将整个项目打包成 tar.gz 格式，排除构建文件和临时文件

set -e

# 获取项目根目录
PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_NAME="MSF"
VERSION="0.1.0"
TIMESTAMP=$(date +"%Y%m%d_%H%M%S")
PACKAGE_NAME="${PROJECT_NAME}-${VERSION}-${TIMESTAMP}"

echo "开始打包 MSF 项目..."
echo "项目根目录: $PROJECT_ROOT"
echo "打包名称: $PACKAGE_NAME"

# 创建临时打包目录
TEMP_DIR=$(mktemp -d)
PACKAGE_DIR="$TEMP_DIR/$PACKAGE_NAME"

echo "创建临时目录: $PACKAGE_DIR"
mkdir -p "$PACKAGE_DIR"

# 复制项目文件，排除不需要的文件和目录
echo "复制项目文件..."

# 使用 rsync 复制文件，排除构建目录和临时文件
rsync -av --progress \
    --exclude='data/' \
    --exclude='build/' \
    --exclude='builddir/' \
    --exclude='_build/' \
    --exclude='dist/' \
    --exclude='out/' \
    --exclude='.vscode/' \
    --exclude='.idea/' \
    --exclude='*.swp' \
    --exclude='*.swo' \
    --exclude='*~' \
    --exclude='*.tmp' \
    --exclude='*.temp' \
    --exclude='*.log' \
    --exclude='*.pid' \
    --exclude='*.seed' \
    --exclude='*.pid.lock' \
    --exclude='vendor/*/prebuilt/' \
    --exclude='.DS_Store' \
    --exclude='Thumbs.db' \
    --exclude='*.o' \
    --exclude='*.so' \
    --exclude='*.dylib' \
    --exclude='*.dll' \
    --exclude='*.exe' \
    --exclude='*.a' \
    --exclude='*.lib' \
    --exclude='*.dSYM/' \
    --exclude='*.su' \
    --exclude='*.idb' \
    --exclude='*.pdb' \
    --exclude='*.gcov' \
    --exclude='*.gcda' \
    --exclude='*.gcno' \
    --exclude='coverage/' \
    --exclude='*.tar.gz' \
    --exclude='*.zip' \
    --exclude='*.deb' \
    --exclude='*.rpm' \
    --exclude='*.bak' \
    --exclude='*.backup' \
    --exclude='*.orig' \
    --exclude='logs/' \
    --exclude='*.log.*' \
    --exclude='.cache/' \
    --exclude='*.cache' \
    --exclude='test.dat' \
    --exclude='package.sh' \
    --exclude='.git/' \
    --exclude='.gitignore' \
    "$PROJECT_ROOT/" "$PACKAGE_DIR/"

# 创建打包信息文件
cat > "$PACKAGE_DIR/PACKAGE_INFO.txt" << EOF
MSF 项目打包信息
================

打包时间: $(date)
版本: $VERSION
打包名称: $PACKAGE_NAME

项目结构:
- src/: 主程序源代码
- plugins/: GStreamer 插件
- config/: 构建配置
- vendor/: 第三方依赖管理
- docs/: 文档
- scripts/: 脚本文件
- tests/: 测试文件

构建说明:
1. 安装依赖: ./vendor/install_deps.sh
2. 配置构建: meson setup builddir
3. 编译: ninja -C builddir
4. 运行: ./run.sh

注意事项:
- 这是一个调试阶段的临时插件项目
- 运行前需要设置 GST_PLUGIN_PATH 环境变量
- 详细说明请参考 README.md
EOF

# 创建 tar.gz 包
echo "创建压缩包..."
cd "$TEMP_DIR"
tar -czf "$PACKAGE_NAME.tar.gz" "$PACKAGE_NAME"

# 移动包到项目根目录
mv "$PACKAGE_NAME.tar.gz" "$PROJECT_ROOT/"

# 清理临时目录
rm -rf "$TEMP_DIR"

echo "打包完成!"
echo "压缩包位置: $PROJECT_ROOT/$PACKAGE_NAME.tar.gz"
echo "压缩包大小: $(du -h "$PROJECT_ROOT/$PACKAGE_NAME.tar.gz" | cut -f1)" 