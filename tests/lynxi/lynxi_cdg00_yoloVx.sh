#!/usr/bin/env bash
# Copyright (C) 2025 MSF Project

set -e  # Exit on any error

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

# Function to print colored output
print_status() {
    echo -e "${BLUE}[INFO]${NC} $1"
}

print_success() {
    echo -e "${GREEN}[SUCCESS]${NC} $1"
}

print_warning() {
    echo -e "${YELLOW}[WARNING]${NC} $1"
}

print_error() {
    echo -e "${RED}[ERROR]${NC} $1"
}

# Get the project root directory
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
print_status "Project root: $PROJECT_ROOT"

#get platform
#-------- 1. 判定 OS --------
case "$(uname -s)" in
    Linux*)     OS=linux ;;
    Darwin*)    OS=darwin ;;
    *)          echo "Unsupported OS: $(uname -s)" >&2; exit 1 ;;
esac

#-------- 2. 判定 CPU 架构 --------
case "$(uname -m)" in
    x86_64|amd64)   ARCH=x86_64 ;;
    aarch64|arm64)  ARCH=aarch64  ;;
    *)              echo "Unsupported arch: $(uname -m)" >&2; exit 1 ;;
esac

#-------- 3. 组合成 PLATFORM --------
PLATFORM="${OS}-${ARCH}"
export PLATFORM

echo "当前平台 -> $PLATFORM"

# Check if build directory exists
INSTALL_DIR="$PROJECT_ROOT/MSF_PLUGINS/$PLATFORM"
if [ ! -d "$INSTALL_DIR" ]; then
    print_error "Build directory not found: $INSTALL_DIR"
    print_error "Please run 'ninja -C builddir' first"
    exit 1
fi

print_status "Environment variables set:"
# Set up environment variables
export GST_PLUGIN_PATH="$INSTALL_DIR:$GST_PLUGIN_PATH"
print_status "  GST_PLUGIN_PATH: $GST_PLUGIN_PATH"

export LD_LIBRARY_PATH=$INSTALL_DIR:$LD_LIBRARY_PATH

# =================================自定义部分
FILTER_ELEM="YoloxDetection"
export GST_DEBUG="*:WARNING,"
print_status "  GST_DEBUG: $GST_DEBUG"
export GST_TRACERS="proctime;interlatency;queuelevel"
export MSF_GST_BRIDGE=1
# Default data file
DEFAULT_DATA_FILE="$PROJECT_ROOT/data/20250404142111_A1_0.dat"
DATA_FILE="$DEFAULT_DATA_FILE"

# Parse command line arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        -f|--file)
            DATA_FILE="$2"
            shift 2
            ;;
        -h|--help)
            echo "Usage: $0 [OPTIONS]"
            echo "Options:"
            echo "  -f, --file FILE    Specify input video file (default: $DEFAULT_DATA_FILE)"
            echo "  -h, --help         Show this help message"
            exit 0
            ;;
        *)
            print_error "Unknown option: $1"
            print_error "Use -h or --help for usage information"
            exit 1
            ;;
    esac
done

# Check if data file exists
if [ ! -f "$DATA_FILE" ]; then
    print_error "Data file not found: $DATA_FILE"
    print_error "Please ensure the data file exists"
    exit 1
fi

print_status "Using data file: $DATA_FILE"

###########################################################
# CDG00Src →videoconvert -> YoloVx → 
# Yolo type (0=YOLOV5, 1=YOLOV8, 2=YOLOV9)
###########################################################
test_filter_proc_time() {
    local pipeline="CDG00Src location=$DATA_FILE \
          image-height=4096 stride-lines=128 fps=30 do-timestamp=true \
        ! videoconvert \
        ! $FILTER_ELEM yolo-type=1 model-path=../../data/Net_V8_ONNX nms-threshold=0.3 confidence-threshold=0.6 \
        ! CDG00Overlay font-scale=20 font-thickness=3 \
        ! videoscale ! video/x-raw,format=GRAY8,width=1024,height=1024,framerate=30/1 \
        ! videoconvert \
        ! filesink location=raw.gray"

    print_status "Launching pipeline >>>"
    print_status "$pipeline"

    # 运行 pipeline
    if gst-launch-1.0 -e $pipeline; then
        if [[ -s "$output_fn" ]]; then
            print_success "Filtered file created: $output_fn"
        else
            print_error "Pipeline ended but output file missing/empty!"
            return 1
        fi
    else
        print_error "gst-launch failed!"
        return 1
    fi
}

###########################################################
# main 入口
###########################################################
main() {
    print_status "====  MSF BinFileSrc MP4-Filter Test  ===="

    # 简单检查工具链
    for tool in gst-launch-1.0 gst-inspect-1.0; do
        command -v $tool >/dev/null 2>&1 || {
            print_error "$tool not found in PATH"
            exit 1
        }
    done

    # 可选：确认所需元素都已注册
    for elem in qtdemux decodebin videoconvert x264enc qtmux filesrc filesink; do
        if ! gst-inspect-1.0 "$elem" &>/dev/null; then
            print_error "Missing required element: $elem"
            exit 1
        fi
    done

    # 确认自定义元素是否存在（不存在就警告，但继续跑）
    if ! gst-inspect-1.0 "$FILTER_ELEM" &>/dev/null; then
        print_warning "Custom filter '$FILTER_ELEM' not found, using dummy 'videobalance' instead"
        FILTER_ELEM="videobalance saturation=0.0"
    fi

    # 执行测试
    test_filter_proc_time
    print_status "====  Test finished  ===="
}

main "$@"

