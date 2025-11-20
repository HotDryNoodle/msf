#!/usr/bin/env bash
# Copyright (C) 2025 MSF Project
# YOLOv8 Object Detection Plugin Test Script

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

# =================================自定义部分
FILTER_ELEM="Yolov8Detection"
export GST_DEBUG="*:WARNING,$FILTER_ELEM:5"
print_status "  GST_DEBUG: $GST_DEBUG"

# Default files
DEFAULT_DATA_FILE="$PROJECT_ROOT/data/13-2.mp4"
DEFAULT_MODEL_FILE="$PROJECT_ROOT/data/best.torchscript"
DATA_FILE="$DEFAULT_DATA_FILE"
MODEL_FILE="$DEFAULT_MODEL_FILE"

# Parse command line arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        -f|--file)
            DATA_FILE="$2"
            shift 2
            ;;
        -m|--model)
            MODEL_FILE="$2"
            shift 2
            ;;
        -h|--help)
            echo "Usage: $0 [OPTIONS]"
            echo "Options:"
            echo "  -f, --file FILE    Specify input video file (default: $DEFAULT_DATA_FILE)"
            echo "  -m, --model FILE   Specify YOLOv8 model file (default: $DEFAULT_MODEL_FILE)"
            echo "  -h, --help         Show this help message"
            echo ""
            echo "Example:"
            echo "  $0 -f data/my_video.mp4 -m data/my_yolov8_model.torchscript"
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
    print_error "Please ensure the video file exists"
    exit 1
fi

# Check if model file exists
if [ ! -f "$MODEL_FILE" ]; then
    print_error "Model file not found: $MODEL_FILE"
    print_error "Please ensure the YOLOv8 TorchScript model file exists"
    print_error "You can download a YOLOv8 model and convert it to TorchScript format"
    exit 1
fi

print_status "Using video file: $DATA_FILE"
print_status "Using model file: $MODEL_FILE"

###########################################################
# 测试函数：mp4 → YOLOv8检测 → mp4
# param: model-path=\"${MODEL_FILE}\" confidence-threshold=0.25 nms-threshold=0.45 draw-detections=true use-mps=true 
###########################################################
test_yolov8_detection() {
    local output_fn="yolov8_detection_output.mp4"
    local pipeline="filesrc location=${DATA_FILE} \
        ! qtdemux name=demux \
        demux.video_0 ! queue ! decodebin ! videoconvert \
        ! $FILTER_ELEM model-path=\"${MODEL_FILE}\" confidence-threshold=0.5 nms-threshold=0.45 draw-detections=true use-mps=true \
        ! videoconvert \
        ! x264enc ! qtmux ! filesink location=${output_fn}"

    print_status "Launching YOLOv8 detection pipeline >>>"
    print_status "$pipeline"

    # 运行 pipeline
    if gst-launch-1.0 -e $pipeline; then
        if [[ -s "$output_fn" ]]; then
            print_success "YOLOv8 detection output file created: $output_fn"
            print_success "You can play the output file to see the detected objects with bounding boxes"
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
# 测试函数：实时显示（可选）
###########################################################
test_yolov8_realtime() {
    print_status "Running YOLOv8 detection with real-time display..."
    
    local pipeline="filesrc location=${DATA_FILE} \
        ! qtdemux name=demux \
        demux.video_0 ! queue ! decodebin ! videoconvert \
        ! $FILTER_ELEM model-path=\"${MODEL_FILE}\" confidence-threshold=0.25 nms-threshold=0.45 draw-detections=true use-mps=true \
        ! videoconvert ! autovideosink"

    print_status "Launching real-time YOLOv8 detection pipeline >>>"
    print_status "$pipeline"
    print_status "Press Ctrl+C to stop..."

    # 运行实时pipeline
    gst-launch-1.0 $pipeline || print_warning "Real-time display failed or was interrupted"
}

###########################################################
# main 入口
###########################################################
main() {
    print_status "====  MSF YOLOv8 Object Detection Test  ===="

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

    # 确认YOLOv8检测元素是否存在
    if ! gst-inspect-1.0 "$FILTER_ELEM" &>/dev/null; then
        print_error "YOLOv8 detection filter '$FILTER_ELEM' not found!"
        print_error "Please ensure the plugin is built and installed correctly"
        print_error "You can check with: gst-inspect-1.0 --print-all | grep yolov8"
        exit 1
    fi

    print_success "YOLOv8 detection element '$FILTER_ELEM' found!"
    
    # 显示YOLOv8元素的详细信息
    print_status "YOLOv8 detection element properties:"
    gst-inspect-1.0 "$FILTER_ELEM" | grep -A 20 "Element Properties:" || true

    # 执行测试
    print_status "Starting YOLOv8 object detection test..."
    test_yolov8_detection
    
    print_status "====  YOLOv8 Detection Test finished  ===="
    print_status "You can also run real-time detection by adding '--realtime' flag (if implemented)"
}

main "$@"
