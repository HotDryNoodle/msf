#!/bin/bash

# MSF 文档本地预览脚本

set -e

DOCS_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PORT="${1:-3000}"

echo "========================================="
echo "MSF 文档服务器"
echo "========================================="
echo ""
echo "启动本地文档服务器..."
echo "端口: $PORT"
echo "文档目录: $DOCS_DIR"
echo ""

# 检查 Python
if command -v python3 &> /dev/null; then
    PYTHON_CMD="python3"
elif command -v python &> /dev/null; then
    PYTHON_CMD="python"
else
    echo "错误: 未找到 Python"
    echo "请安装 Python 3 或使用其他方式预览文档"
    echo "参考: HOW_TO_VIEW.md"
    exit 1
fi

echo "使用 $PYTHON_CMD"
echo ""
echo "========================================="
echo "✅ 文档服务器已启动"
echo "========================================="
echo ""
echo "在浏览器中打开以下地址："
echo ""
echo "    http://localhost:$PORT"
echo ""
echo "按 Ctrl+C 停止服务器"
echo ""

cd "$DOCS_DIR"
$PYTHON_CMD -m http.server $PORT

