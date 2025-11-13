#!/bin/bash

# MSF 项目第三方依赖安装脚本
# 用于自动检测和安装所需的 GStreamer 和 GLib 依赖

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(dirname "$SCRIPT_DIR")"

echo "MSF 项目依赖管理工具"
echo "===================="

# 颜色定义
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# 函数：打印带颜色的消息
print_info() {
    echo -e "${GREEN}[INFO]${NC} $1"
}

print_warning() {
    echo -e "${YELLOW}[WARNING]${NC} $1"
}

print_error() {
    echo -e "${RED}[ERROR]${NC} $1"
}

# 检测操作系统
detect_os() {
    if [[ "$OSTYPE" == "linux-gnu"* ]]; then
        if command -v apt-get &> /dev/null; then
            OS="ubuntu"
        elif command -v yum &> /dev/null; then
            OS="centos"
        elif command -v dnf &> /dev/null; then
            OS="fedora"
        else
            OS="linux"
        fi
    elif [[ "$OSTYPE" == "darwin"* ]]; then
        OS="macos"
    else
        OS="unknown"
    fi
}

# 检查依赖是否已安装
check_dependency() {
    local dep_name=$1
    if pkg-config --exists "$dep_name" 2>/dev/null; then
        local version=$(pkg-config --modversion "$dep_name" 2>/dev/null)
        print_info "$dep_name 已安装 (版本: $version)"
        return 0
    else
        print_warning "$dep_name 未找到"
        return 1
    fi
}

# Ubuntu/Debian 安装
install_ubuntu() {
    print_info "在 Ubuntu/Debian 系统上安装依赖..."
    
    sudo apt-get update
    sudo apt-get install -y \
        libgstreamer1.0-dev \
        libgstreamer-plugins-base1.0-dev \
        libgstreamer-plugins-good1.0-dev \
        libgstreamer-plugins-bad1.0-dev \
        gstreamer1.0-plugins-ugly \
        gstreamer1.0-libav \
        gstreamer1.0-tools \
        libglib2.0-dev \
        pkg-config
}

# CentOS/RHEL 安装  
install_centos() {
    print_info "在 CentOS/RHEL 系统上安装依赖..."
    
    sudo yum install -y epel-release
    sudo yum install -y \
        gstreamer1-devel \
        gstreamer1-plugins-base-devel \
        gstreamer1-plugins-good \
        gstreamer1-plugins-bad-free \
        gstreamer1-plugins-ugly-free \
        glib2-devel \
        pkgconfig
}

# Fedora 安装
install_fedora() {
    print_info "在 Fedora 系统上安装依赖..."
    
    sudo dnf install -y \
        gstreamer1-devel \
        gstreamer1-plugins-base-devel \
        gstreamer1-plugins-good \
        gstreamer1-plugins-bad-free \
        gstreamer1-plugins-ugly-free \
        glib2-devel \
        pkgconfig
}

# macOS 安装
install_macos() {
    print_info "在 macOS 系统上安装依赖..."
    
    if ! command -v brew &> /dev/null; then
        print_error "请先安装 Homebrew: https://brew.sh"
        exit 1
    fi
    
    brew install gstreamer gst-plugins-base gst-plugins-good gst-plugins-bad gst-plugins-ugly glib pkg-config
}

# 主安装函数
install_dependencies() {
    detect_os
    
    case $OS in
        ubuntu)
            install_ubuntu
            ;;
        centos)
            install_centos
            ;;
        fedora)
            install_fedora
            ;;
        macos)
            install_macos
            ;;
        *)
            print_error "不支持的操作系统: $OSTYPE"
            print_info "请手动安装以下依赖:"
            print_info "  - GStreamer 1.0 development packages"
            print_info "  - GLib 2.0 development packages"
            print_info "  - pkg-config"
            exit 1
            ;;
    esac
}

# 验证安装
verify_installation() {
    print_info "验证依赖安装..."
    
    local all_found=true
    
    if ! check_dependency "gstreamer-1.0"; then
        all_found=false
    fi
    
    if ! check_dependency "gstreamer-base-1.0"; then
        all_found=false
    fi
    
    if ! check_dependency "gstreamer-video-1.0"; then
        all_found=false
    fi
    
    if ! check_dependency "glib-2.0"; then
        all_found=false
    fi
    
    if ! check_dependency "gobject-2.0"; then
        all_found=false
    fi
    
    if $all_found; then
        print_info "所有依赖安装成功！"
        print_info "现在可以运行: meson setup build"
        return 0
    else
        print_error "部分依赖安装失败，请检查错误信息"
        return 1
    fi
}

# 显示帮助信息
show_help() {
    echo "用法: $0 [选项]"
    echo ""
    echo "选项:"
    echo "  install     安装依赖"
    echo "  check       检查依赖状态"
    echo "  help        显示此帮助信息"
    echo ""
    echo "示例:"
    echo "  $0 install          # 安装所有依赖"
    echo "  $0 check            # 检查依赖状态"
}

# 检查依赖状态
check_status() {
    print_info "检查依赖状态..."
    
    check_dependency "gstreamer-1.0"
    check_dependency "gstreamer-base-1.0"
    check_dependency "gstreamer-video-1.0"  
    check_dependency "glib-2.0"
    check_dependency "gobject-2.0"
}

# 主程序
main() {
    case "${1:-help}" in
        install)
            install_dependencies
            verify_installation
            ;;
        check)
            check_status
            ;;
        help|--help|-h)
            show_help
            ;;
        *)
            print_error "未知选项: $1"
            show_help
            exit 1
            ;;
    esac
}

main "$@" 