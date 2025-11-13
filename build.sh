#!/bin/bash

# MSF 项目快速操作脚本
# 用于便捷地对meson工程项目进行 setup、compile、install 等操作

set -e  # 遇到错误时退出

LD_LIBRARY_PATH=/usr/lib/llvm-19/lib/:$LD_LIBRARY_PATH
# 项目根目录
PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$PROJECT_ROOT/builddir"
CONFIG_DIR="$PROJECT_ROOT/config"

# 颜色定义
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# 日志函数
log_info() {
    echo -e "${BLUE}[INFO]${NC} $1"
}

log_success() {
    echo -e "${GREEN}[SUCCESS]${NC} $1"
}

log_warning() {
    echo -e "${YELLOW}[WARNING]${NC} $1"
}

log_error() {
    echo -e "${RED}[ERROR]${NC} $1"
}

# 平台检测
detect_platform() {
    case "$(uname -s)" in
        Darwin)
            echo "darwin"
            ;;
        Linux)
            echo "linux"
            ;;
        MINGW*|CYGWIN*|MSYS*)
            echo "windows"
            ;;
        *)
            echo "unknown"
            ;;
    esac
}

# 获取默认配置文件
get_default_config() {
    local platform=$(detect_platform)
    local config_file="$CONFIG_DIR/${platform}.ini"
    
    if [ -f "$config_file" ]; then
        echo "$config_file"
    else
        log_error "无法找到平台 '$platform' 的配置文件: $config_file"
        exit 1
    fi
}

# 显示帮助信息
show_help() {
    cat << EOF
MSF 项目快速操作脚本

用法: $0 <command> [options]

命令:
  setup [config_file]     - 设置构建环境
                          可选参数：配置文件路径（默认根据平台自动选择）
  compile                 - 编译项目
  install                 - 安装项目
  clean                   - 清理构建文件
  rebuild                 - 重新构建（相当于 clean + setup + compile）
  test                    - 运行测试
  run                     - 运行应用程序
  status                  - 显示项目状态
  list-configs           - 列出可用的配置文件

选项:
  -h, --help             - 显示此帮助信息
  -v, --verbose          - 详细输出
  --cross-file <file>    - 指定交叉编译配置文件
  --native-file <file>   - 指定本地编译配置文件

示例:
  $0 setup                                    # 使用默认配置设置
  $0 setup config/darwin.ini                 # 使用指定配置文件
  $0 setup --cross-file config/cross-lin-aarch64.ini  # 交叉编译设置
  $0 compile                                  # 编译项目
  $0 rebuild                                  # 完整重新构建
  $0 run                                      # 运行应用

EOF
}

# 列出配置文件
list_configs() {
    log_info "可用的配置文件："
    if [ -d "$CONFIG_DIR" ]; then
        find "$CONFIG_DIR" -name "*.ini" -type f | sort | while read -r config; do
            local basename=$(basename "$config")
            local platform=""
            
            case "$basename" in
                darwin.ini) platform="(macOS 本地)" ;;
                linux.ini) platform="(Linux 本地)" ;;
                windows.ini) platform="(Windows 本地)" ;;
                cross-*) platform="(交叉编译)" ;;
                *) platform="" ;;
            esac
            
            echo "  - $config $platform"
        done
    else
        log_error "配置目录不存在: $CONFIG_DIR"
    fi
}

# 显示项目状态
show_status() {
    log_info "MSF 项目状态"
    echo "===================="
    echo "项目根目录: $PROJECT_ROOT"
    echo "构建目录: $BUILD_DIR"
    echo "配置目录: $CONFIG_DIR"
    echo "当前平台: $(detect_platform)"
    echo "默认配置: $(get_default_config 2>/dev/null || echo '未找到')"
    
    if [ -d "$BUILD_DIR" ]; then
        echo "构建状态: 已初始化"
        if [ -f "$BUILD_DIR/build.ninja" ]; then
            echo "Ninja 文件: 存在"
        else
            echo "Ninja 文件: 不存在"
        fi
    else
        echo "构建状态: 未初始化"
    fi
    
    echo "===================="
}

# Setup 函数
cmd_setup() {
    local config_file=""
    local cross_file=""
    local native_file=""
    local meson_args=""
    
    # 解析参数
    while [[ $# -gt 0 ]]; do
        case $1 in
            --cross-file)
                cross_file="$2"
                shift 2
                ;;
            -c)
                cross_file="$2"
                shift 2
                ;;
            --native-file)
                native_file="$2"
                shift 2
                ;;
            -n)
                native_file="$2"
                shift 2
                ;;
            --wipe)
                local wipe=true
                shift
                ;;
            -w)
                local wipe=true
                shift
                ;;   
            --reconfigure)
                local reconfigure=true
                shift
                ;;
            -r)
                local reconfigure=true
                shift
                ;;               
            -*)
                log_error "未知选项: $1"
                exit 1
                ;;
            *)
                config_file="$1"
                shift
                ;;
        esac
    done
    
    # 确定使用的配置文件
    if [ -n "$cross_file" ]; then
        if [ ! -f "$cross_file" ]; then
            log_error "交叉编译配置文件不存在: $cross_file"
            exit 1
        fi
        meson_args="--cross-file $cross_file"
        log_info "使用交叉编译配置: $cross_file"
    elif [ -n "$native_file" ]; then
        if [ ! -f "$native_file" ]; then
            log_error "本地配置文件不存在: $native_file"
            exit 1
        fi
        meson_args="--native-file $native_file"
        log_info "使用本地配置: $native_file"
    elif [ -n "$config_file" ]; then
        if [ ! -f "$config_file" ]; then
            log_error "配置文件不存在: $config_file"
            exit 1
        fi
        meson_args="--native-file $config_file"
        log_info "使用配置文件: $config_file"
    else
        config_file=$(get_default_config)
        meson_args="--native-file $config_file"
        log_info "使用默认配置: $config_file"
    fi
    
    # 如果构建目录已存在，询问是否重新配置
    if [ -d "$BUILD_DIR" ]; then
        log_warning "构建目录已存在，将重新配置..."
        # 添加 --wipe 或 --reconfigure 选项
        if [ "$wipe" = true ]; then
            meson_args="$meson_args --wipe"
            log_info "使用 --wipe 选项清空构建目录"
        elif [ "$reconfigure" = true ]; then
            meson_args="$meson_args --reconfigure"
            log_info "使用 --reconfigure 选项重新配置"
        else
            log_warning "构建目录已存在，没有正确setup的配置选项 --wipe or --reconfigure"
            exit 1
        fi
    fi
    
    cd "$PROJECT_ROOT"
    log_info "正在设置构建环境..."
    
    if meson setup $meson_args "$BUILD_DIR" .; then
        log_success "构建环境设置完成"
    else
        log_error "构建环境设置失败"
        exit 1
    fi
}

# Compile 函数
cmd_compile() {
    if [ ! -d "$BUILD_DIR" ]; then
        log_error "构建目录不存在，请先运行 setup"
        exit 1
    fi
    
    cd "$PROJECT_ROOT"
    log_info "正在编译项目..."
    
    if meson compile -C "$BUILD_DIR"; then
        log_success "编译完成"
    else
        log_error "编译失败"
        exit 1
    fi
}

# Install 函数
cmd_install() {
    if [ ! -d "$BUILD_DIR" ]; then
        log_error "构建目录不存在，请先运行 setup"
        exit 1
    fi
    
    cd "$PROJECT_ROOT"
    log_info "正在安装项目..."
    
    if meson install -C "$BUILD_DIR"; then
        log_success "安装完成"
    else
        log_error "安装失败"
        exit 1
    fi
}

# Clean 函数
cmd_clean() {
    if [ -d "$BUILD_DIR" ]; then
        log_info "正在清理构建目录..."
        rm -rf "$BUILD_DIR"
        log_success "构建目录已清理"
    else
        log_info "构建目录不存在，无需清理"
    fi
}

# Rebuild 函数
cmd_rebuild() {
    log_info "开始重新构建..."
    cmd_clean
    cmd_setup "$@"
    cmd_compile
    log_success "重新构建完成"
}

# Test 函数
cmd_test() {
    if [ ! -d "$BUILD_DIR" ]; then
        log_error "构建目录不存在，请先运行 setup"
        exit 1
    fi
    
    cd "$PROJECT_ROOT"
    log_info "正在运行测试..."
    
    if meson test -C "$BUILD_DIR"; then
        log_success "测试完成"
    else
        log_error "测试失败"
        exit 1
    fi
}

# Run 函数
cmd_run() {
    if [ ! -f "$PROJECT_ROOT/run.sh" ]; then
        log_error "运行脚本不存在: run.sh"
        exit 1
    fi
    
    log_info "正在运行应用程序..."
    cd "$PROJECT_ROOT"
    ./run.sh
}

# 主函数
main() {
    if [[ $# -eq 0 ]]; then
        show_help
        exit 1
    fi
    
    local command="$1"
    shift
    
    case "$command" in
        setup)
            cmd_setup "$@"
            ;;
        compile)
            cmd_compile
            ;;
        install)
            cmd_install
            ;;
        clean)
            cmd_clean
            ;;
        rebuild)
            cmd_rebuild "$@"
            ;;
        test)
            cmd_test
            ;;
        run)
            cmd_run
            ;;
        status)
            show_status
            ;;
        list-configs)
            list_configs
            ;;
        -h|--help)
            show_help
            ;;
        *)
            log_error "未知命令: $command"
            echo
            show_help
            exit 1
            ;;
    esac
}

# 执行主函数
main "$@"
