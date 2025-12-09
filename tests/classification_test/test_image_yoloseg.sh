#!/usr/bin/env bash
# YOLOv8-Seg (MPS) Image Batch Test

set -e

# Colors
RED='\033[0;31m'
GREEN='\033[0;32m'
BLUE='\033[0;34m'
YELLOW='\033[1;33m'
NC='\033[0m'

print_status() { echo -e "${BLUE}[INFO]${NC} $1"; }
print_success() { echo -e "${GREEN}[SUCCESS]${NC} $1"; }
print_error() { echo -e "${RED}[ERROR]${NC} $1"; }
print_warning() { echo -e "${YELLOW}[WARNING]${NC} $1"; }

# Paths
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
PLATFORM="$(uname -s)-$(uname -m)"

# Config (can be overridden via args)
INPUT_DIR="${PROJECT_ROOT}/data/classification"
OUTPUT_DIR="${PROJECT_ROOT}/output_seg"
MODEL_PATH="${PROJECT_ROOT}/data/yolov8n-seg_mps.torchscript"
EFFECT_MODE="add-mask-inv" # show-mask | add-mask | add-mask-inv

usage() {
    echo "Usage: $0 [OPTIONS]"
    echo "Options:"
    echo "  -d, --dir DIR       Input directory (default: ${INPUT_DIR})"
    echo "  -m, --model FILE    TorchScript model (default: ${MODEL_PATH})"
    echo "  -o, --output DIR    Output directory (default: ${OUTPUT_DIR})"
    echo "  -e, --effect MODE   show-mask | add-mask | add-mask-inv (default: show-mask)"
    echo "  -h, --help          Show this help message"
}

while [[ $# -gt 0 ]]; do
    case $1 in
        -d|--dir) INPUT_DIR="$2"; shift 2 ;;
        -m|--model) MODEL_PATH="$2"; shift 2 ;;
        -o|--output) OUTPUT_DIR="$2"; shift 2 ;;
        -e|--effect) EFFECT_MODE="$2"; shift 2 ;;
        -h|--help) usage; exit 0 ;;
        *) print_error "Unknown option: $1"; usage; exit 1 ;;
    esac
done

# Check build dir
INSTALL_DIR="$PROJECT_ROOT/MSF_PLUGINS/$PLATFORM"
if [ ! -d "$INSTALL_DIR" ]; then
    INSTALL_DIR="$PROJECT_ROOT/MSF_PLUGINS/darwin-aarch64" # Fallback for dev env
fi

if [ ! -d "$INSTALL_DIR" ]; then
    print_error "Plugin directory not found: $INSTALL_DIR"
    exit 1
fi

export GST_PLUGIN_PATH="$INSTALL_DIR:$GST_PLUGIN_PATH"
print_status "GST_PLUGIN_PATH: $GST_PLUGIN_PATH"

export LD_LIBRARY_PATH="$INSTALL_DIR:$LD_LIBRARY_PATH"
print_status "LD_LIBRARY_PATH: $LD_LIBRARY_PATH"

export GST_DEBUG="*:WARNING,default:5"
print_status "GST_DEBUG: $GST_DEBUG"

# Validate inputs
if [ ! -d "$INPUT_DIR" ]; then
    print_error "Input directory not found: $INPUT_DIR"
    exit 1
fi

if [ ! -f "$MODEL_PATH" ]; then
    print_error "Model file not found: $MODEL_PATH"
    exit 1
fi

rm -rf "$OUTPUT_DIR"
mkdir -p "$OUTPUT_DIR"

# Check elements
print_status "Checking GStreamer elements..."
for elem in ImgScanSrc YoloSegMps videoconvert ClassFileSink; do
    if ! gst-inspect-1.0 "$elem" &>/dev/null; then
        print_error "Element not found: $elem"
        exit 1
    fi
done
print_success "All required elements found."

print_status "Running YOLOv8-Seg pipeline..."
print_status "Input dir: $INPUT_DIR"
print_status "Model: $MODEL_PATH"
print_status "Effect: $EFFECT_MODE"
print_status "Output dir: $OUTPUT_DIR"

PIPELINE="ImgScanSrc directory=${INPUT_DIR} recursive=false extensions=jpg,png,jpeg ! \
          videoconvert ! \
          YoloSegMps model-path=${MODEL_PATH} effect=${EFFECT_MODE} use-mps=true ! \
          ClassFileSink output-directory=${OUTPUT_DIR} write-buffer=true preserve-path=false"

print_status "Pipeline command:"
print_status "  $PIPELINE"
print_status ""

gst-launch-1.0 -e $PIPELINE 2>&1 | tee "${OUTPUT_DIR}/pipeline.log" || {
    print_error "Pipeline failed. Check log: ${OUTPUT_DIR}/pipeline.log"
    exit 1
}

print_status "Log file: ${OUTPUT_DIR}/pipeline.log"
