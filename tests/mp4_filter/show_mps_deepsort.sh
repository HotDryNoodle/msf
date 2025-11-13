#!/usr/bin/env bash
# Copyright (C) 2025 MSF Project
# DeepSort Multi-Object Tracking Test Script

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

# Get platform
#-------- 1. Determine OS --------
case "$(uname -s)" in
    Linux*)     OS=linux ;;
    Darwin*)    OS=darwin ;;
    *)          echo "Unsupported OS: $(uname -s)" >&2; exit 1 ;;
esac

#-------- 2. Determine CPU architecture --------
case "$(uname -m)" in
    x86_64|amd64)   ARCH=x86_64 ;;
    aarch64|arm64)  ARCH=aarch64  ;;
    *)              echo "Unsupported arch: $(uname -m)" >&2; exit 1 ;;
esac

#-------- 3. Combine to PLATFORM --------
PLATFORM="${OS}-${ARCH}"
export PLATFORM

echo "Current platform -> $PLATFORM"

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

# ================================= Custom part
FILTER_ELEM="deepsorttracking"
export GST_DEBUG="*:WARNING,$FILTER_ELEM:4"
print_status "  GST_DEBUG: $GST_DEBUG"

# Default model paths
DEFAULT_DETECT_MODEL="$PROJECT_ROOT/data/yolov8n_mps.torchscript"
DEFAULT_FEATURE_MODEL="$PROJECT_ROOT/data/osnet_reid.torchscript"
DEFAULT_DATA_FILE="$PROJECT_ROOT/data/test_fruit.mp4"

DETECT_MODEL="$DEFAULT_DETECT_MODEL"
FEATURE_MODEL="$DEFAULT_FEATURE_MODEL"
DATA_FILE="$DEFAULT_DATA_FILE"
OUTPUT_FILE="deepsort_output.mp4"

# Parse command line arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        -m|--detect-model)
            DETECT_MODEL="$2"
            shift 2
            ;;
        -e|--feature-model)
            FEATURE_MODEL="$2"
            shift 2
            ;;
        -f|--file)
            DATA_FILE="$2"
            shift 2
            ;;
        -o|--output)
            OUTPUT_FILE="$2"
            shift 2
            ;;
        -h|--help)
            echo "Usage: $0 [OPTIONS]"
            echo "Options:"
            echo "  -m, --detect-model FILE    Specify detection model path (default: $DEFAULT_DETECT_MODEL)"
            echo "  -e, --feature-model FILE   Specify feature extraction model path (default: $DEFAULT_FEATURE_MODEL)"
            echo "  -f, --file FILE            Specify input video file (default: $DEFAULT_DATA_FILE)"
            echo "  -o, --output FILE          Specify output video file (default: deepsort_output.mp4)"
            echo "  -h, --help                 Show this help message"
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
    print_error "Input video file not found: $DATA_FILE"
    print_error "Please ensure the video file exists"
    exit 1
fi

# Check if detection model exists
if [ ! -f "$DETECT_MODEL" ]; then
    print_error "Detection model not found: $DETECT_MODEL"
    print_error "Please ensure the YOLOv8 model exists"
    exit 1
fi

# Check if feature model exists
if [ ! -f "$FEATURE_MODEL" ]; then
    print_error "Feature extraction model not found: $FEATURE_MODEL"
    print_error "Please run: cd $PROJECT_ROOT/data && conda run -n cv python download_reid_model.py"
    exit 1
fi

print_status "Using input video: $DATA_FILE"
print_status "Using detection model: $DETECT_MODEL"
print_status "Using feature model: $FEATURE_MODEL"
print_status "Output will be saved to: $OUTPUT_FILE"

###########################################################
# Test function: mp4 → DeepSort tracking → display
# 
# 管道配置说明：
# - queue max-size-buffers=2: 限制缓冲区大小，实现更紧密的帧处理同步
# - autovideosink sync=false: 禁用时间戳同步，按处理速度显示而非实时播放
# - autovideosink qos=false: 禁用 QoS 机制，防止丢帧
# 
# 这样配置后，管道会等待 DeepSort 处理完一帧后再采集下一帧，
# 避免因处理速度跟不上而导致的丢帧和卡顿问题。
###########################################################
test_deepsort_tracking() {
    local pipeline="filesrc location=${DATA_FILE} \
        ! qtdemux name=demux \
        demux.video_0 ! queue max-size-buffers=2 ! decodebin ! videoconvert \
        ! $FILTER_ELEM detect-model-path=${DETECT_MODEL} \
                       feature-model-path=${FEATURE_MODEL} \
                       confidence-threshold=0.5 \
                       nms-threshold=0.45 \
                       max-cosine-distance=0.2 \
                       nn-budget=100 \
                       max-age=30 \
                       use-mps=true \
                       draw-tracks=true \
        ! queue max-size-buffers=2 ! videoconvert ! autovideosink sync=false"

    print_status "Launching pipeline >>>"
    print_status "$pipeline"

    # Run pipeline
    if gst-launch-1.0 -e $pipeline; then
        if [[ -s "$OUTPUT_FILE" ]]; then
            print_success "Tracking output created: $OUTPUT_FILE"
            print_success "You can now view the tracked video with tracking IDs"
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
# main entry
###########################################################
main() {
    print_status "====  MSF DeepSort Multi-Object Tracking Test  ===="

    # Simple check for toolchain
    for tool in gst-launch-1.0 gst-inspect-1.0; do
        command -v $tool >/dev/null 2>&1 || {
            print_error "$tool not found in PATH"
            exit 1
        }
    done

    # Check if required elements are registered
    for elem in qtdemux decodebin videoconvert x264enc qtmux filesrc filesink; do
        if ! gst-inspect-1.0 "$elem" &>/dev/null; then
            print_error "Missing required element: $elem"
            exit 1
        fi
    done

    # Check if custom element exists
    if ! gst-inspect-1.0 "$FILTER_ELEM" &>/dev/null; then
        print_error "Custom filter '$FILTER_ELEM' not found"
        print_error "Please ensure the plugin is built and installed correctly"
        exit 1
    else
        print_success "Found DeepSort tracking element: $FILTER_ELEM"
    fi

    # Execute test
    test_deepsort_tracking
    print_status "====  Test finished  ===="
}

main "$@"


