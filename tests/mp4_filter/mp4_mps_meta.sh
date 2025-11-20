#!/usr/bin/env bash
# Copyright (C) 2025 MSF Project
# DeepSort Multi-Object Tracking Test Script with Meta Checker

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
FILTER_ELEM="DeepSortTracking"
export GST_DEBUG="*:WARNING,$FILTER_ELEM:4,MetaCheckerSink:5"
print_status "  GST_DEBUG: $GST_DEBUG"

# Default model paths
DEFAULT_DETECT_MODEL="$PROJECT_ROOT/data/best.torchscript"
DEFAULT_FEATURE_MODEL="$PROJECT_ROOT/data/osnet_reid.torchscript"
DEFAULT_DATA_FILE="$PROJECT_ROOT/data/13-2.mp4"
DEFAULT_META_OUTPUT="meta_check_output.txt"

DETECT_MODEL="$DEFAULT_DETECT_MODEL"
FEATURE_MODEL="$DEFAULT_FEATURE_MODEL"
DATA_FILE="$DEFAULT_DATA_FILE"
META_OUTPUT_FILE="$DEFAULT_META_OUTPUT"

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
            META_OUTPUT_FILE="$2"
            shift 2
            ;;
        -h|--help)
            echo "Usage: $0 [OPTIONS]"
            echo "Options:"
            echo "  -m, --detect-model FILE    Specify detection model path (default: $DEFAULT_DETECT_MODEL)"
            echo "  -e, --feature-model FILE   Specify feature extraction model path (default: $DEFAULT_FEATURE_MODEL)"
            echo "  -f, --file FILE            Specify input video file (default: $DEFAULT_DATA_FILE)"
            echo "  -o, --output FILE          Specify meta output file (default: $DEFAULT_META_OUTPUT)"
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
print_status "Meta output will be saved to: $META_OUTPUT_FILE"

###########################################################
# Test function: mp4 → DeepSort tracking → meta check
# 
# 管道说明：
# - 读取 MP4 视频并解码
# - DeepSort 进行多目标跟踪（添加 TrackingMeta）
# - MetaCheckerSink 检查并记录所有 meta 信息到文件
###########################################################
test_deepsort_meta() {
    local pipeline="filesrc location=${DATA_FILE} \
        ! qtdemux name=demux \
        demux.video_0 ! queue ! decodebin ! videoconvert \
        ! $FILTER_ELEM detect-model-path=${DETECT_MODEL} \
                       feature-model-path=${FEATURE_MODEL} \
                       confidence-threshold=0.5 \
                       nms-threshold=0.45 \
                       max-cosine-distance=0.2 \
                       nn-budget=100 \
                       max-age=30 \
                       use-mps=true \
                       draw-tracks=false \
        ! MetaCheckerSink output-file=${META_OUTPUT_FILE}"

    print_status "Launching pipeline >>>"
    print_status "$pipeline"
    print_status ""
    print_status "Pipeline structure:"
    print_status "  1. Read and decode video"
    print_status "  2. DeepSort tracking (adds TrackingMeta)"
    print_status "  3. MetaCheckerSink logs all meta to file"

    # Run pipeline
    if gst-launch-1.0 -e $pipeline; then
        print_success "Pipeline completed successfully!"
        
        # Check meta output
        if [[ -s "$META_OUTPUT_FILE" ]]; then
            print_success "Meta check output created: $META_OUTPUT_FILE"
            
            # Parse and display statistics
            local frame_count=$(grep -c "^--- Frame #" "$META_OUTPUT_FILE" 2>/dev/null || echo "0")
            local tracking_meta_found=$(grep -c "\[TrackingMeta\] Found!" "$META_OUTPUT_FILE" 2>/dev/null || echo "0")
            local tracking_meta_not_found=$(grep -c "\[TrackingMeta\] Not found" "$META_OUTPUT_FILE" 2>/dev/null || echo "0")
            local total_frames=$(tail -5 "$META_OUTPUT_FILE" | grep "Total frames processed:" | awk '{print $NF}' || echo "0")
            
            print_status ""
            print_status "================ Meta Check Statistics ================"
            print_status "  Total frames processed: $total_frames"
            print_status "  Frames with TrackingMeta: $tracking_meta_found"
            print_status "  Frames without TrackingMeta: $tracking_meta_not_found"
            print_status "======================================================="
            print_status ""
            
            # Show sample output
            print_status "Sample output (first 50 lines):"
            echo "----------------------------------------"
            head -50 "$META_OUTPUT_FILE"
            echo "----------------------------------------"
            print_status ""
            print_status "Sample output (last 30 lines):"
            echo "----------------------------------------"
            tail -30 "$META_OUTPUT_FILE"
            echo "----------------------------------------"
        else
            print_error "Meta check output file missing/empty!"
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
    print_status "====  MSF DeepSort Meta Check Test  ===="

    # Simple check for toolchain
    for tool in gst-launch-1.0 gst-inspect-1.0; do
        command -v $tool >/dev/null 2>&1 || {
            print_error "$tool not found in PATH"
            exit 1
        }
    done

    # Check if required elements are registered
    for elem in qtdemux decodebin videoconvert filesrc; do
        if ! gst-inspect-1.0 "$elem" &>/dev/null; then
            print_error "Missing required element: $elem"
            exit 1
        fi
    done

    # Check if custom elements exist
    if ! gst-inspect-1.0 "$FILTER_ELEM" &>/dev/null; then
        print_error "Custom filter '$FILTER_ELEM' not found"
        print_error "Please ensure the plugin is built and installed correctly"
        exit 1
    else
        print_success "Found DeepSort tracking element: $FILTER_ELEM"
    fi
    
    if ! gst-inspect-1.0 "MetaCheckerSink" &>/dev/null; then
        print_error "Custom sink 'MetaCheckerSink' not found"
        print_error "Please ensure the sink plugin is built and installed correctly"
        exit 1
    else
        print_success "Found Meta Checker sink element: MetaCheckerSink"
    fi

    # Execute test
    test_deepsort_meta
    print_status "====  Test finished  ===="
}

main "$@"

