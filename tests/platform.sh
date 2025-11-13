#!/usr/bin/env bash
# set_platform.sh
# 自动判定运行平台并导出 PLATFORM 变量，供后续步骤使用

set -euo pipefail

#-------- 1. 判定 OS --------
case "$(uname -s)" in
    Linux*)     OS=linux ;;
    Darwin*)    OS=darwin ;;
    *)          echo "Unsupported OS: $(uname -s)" >&2; exit 1 ;;
esac

#-------- 2. 判定 CPU 架构 --------
case "$(uname -m)" in
    x86_64|amd64)   ARCH=x86_64 ;;
    aarch64|arm64)  ARCH=aarch64 ;;
    *)              echo "Unsupported arch: $(uname -m)" >&2; exit 1 ;;
esac

#-------- 3. 组合成 PLATFORM --------
PLATFORM="${OS}-${ARCH}"
export PLATFORM

#-------- 4. 演示：按平台给出不同行为 --------
echo "==> Detected platform: $PLATFORM"

# 假设我们要把不同平台的产物放到不同目录
OUT_DIR="build/$PLATFORM"
mkdir -p "$OUT_DIR"

# 这里随便打印几条，实际可换成 meson/cmake 命令
echo "   Output directory ready: $OUT_DIR"
case "$PLATFORM" in
    linux-x86_64)
        echo "   Now you could run: meson setup $OUT_DIR --prefix=/opt/x86_64"
        ;;
    linux-arm64)
        echo "   Now you could run: meson setup $OUT_DIR --prefix=/opt/arm64"
        ;;
    darwin-x86_64)
        echo "   Now you could run: meson setup $OUT_DIR --prefix=/usr/local/x86_64"
        ;;
    darwin-arm64)
        echo "   Now you could run: meson setup $OUT_DIR --prefix=/opt/homebrew/arm64"
        ;;
esac

# 如果脚本被 source，则父 shell 也能拿到 PLATFORM；
# 如果直接执行，脚本结束后 PLATFORM 会自动消失。