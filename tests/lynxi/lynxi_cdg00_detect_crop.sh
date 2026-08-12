#!/usr/bin/env bash
# Copyright (C) 2025 MSF Project
# CDG00 + YoloxDetection + DetectCropSink test

set -e

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

print_status()  { echo -e "${BLUE}[INFO]${NC} $1"; }
print_success() { echo -e "${GREEN}[SUCCESS]${NC} $1"; }
print_warning() { echo -e "${YELLOW}[WARNING]${NC} $1"; }
print_error()   { echo -e "${RED}[ERROR]${NC} $1"; }

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
print_status "Project root: $PROJECT_ROOT"

case "$(uname -s)" in
    Linux*)  OS=linux ;;
    Darwin*) OS=darwin ;;
    *) print_error "Unsupported OS: $(uname -s)"; exit 1 ;;
esac

case "$(uname -m)" in
    x86_64|amd64)  ARCH=x86_64 ;;
    aarch64|arm64) ARCH=aarch64 ;;
    *) print_error "Unsupported arch: $(uname -m)"; exit 1 ;;
esac

PLATFORM="${OS}-${ARCH}"
export PLATFORM
print_status "Platform: $PLATFORM"

INSTALL_DIR="$PROJECT_ROOT/MSF_PLUGINS/$PLATFORM"
if [ ! -d "$INSTALL_DIR" ]; then
    print_error "Build directory not found: $INSTALL_DIR"
    print_error "Please run 'ninja -C builddir' first"
    exit 1
fi

export GST_PLUGIN_PATH="$INSTALL_DIR:$GST_PLUGIN_PATH"
export LD_LIBRARY_PATH="$INSTALL_DIR:$LD_LIBRARY_PATH"
export GST_DEBUG="*:WARNING,YoloxDetection:4,DetectCropSink:4"
export MSF_GST_BRIDGE=1

DETECT_ELEM="YoloxDetection"
SINK_ELEM="DetectCropSink"

DEFAULT_DATA_FILE="$PROJECT_ROOT/data/20250404142111_A1_0.dat"
DEFAULT_MODEL_PATH="$PROJECT_ROOT/data/Net_V8_ONNX"
DEFAULT_OUTPUT_DIR="$PROJECT_ROOT/res"

DATA_FILE="$DEFAULT_DATA_FILE"
MODEL_PATH="$DEFAULT_MODEL_PATH"
OUTPUT_DIR="$DEFAULT_OUTPUT_DIR"
LOG_FILE="infer_timing.log"

while [[ $# -gt 0 ]]; do
    case $1 in
        -f|--file)
            DATA_FILE="$2"
            shift 2
            ;;
        -m|--model)
            MODEL_PATH="$2"
            shift 2
            ;;
        -o|--output)
            OUTPUT_DIR="$2"
            shift 2
            ;;
        -h|--help)
            echo "Usage: $0 [OPTIONS]"
            echo "Options:"
            echo "  -f, --file FILE     Input CDG00 .dat file (default: $DEFAULT_DATA_FILE)"
            echo "  -m, --model PATH    YOLOv8 Lynxi model dir (default: $DEFAULT_MODEL_PATH)"
            echo "  -o, --output DIR    Output directory (default: $DEFAULT_OUTPUT_DIR)"
            echo "  -h, --help          Show this help message"
            exit 0
            ;;
        *)
            print_error "Unknown option: $1"
            exit 1
            ;;
    esac
done

[ -f "$DATA_FILE" ] || { print_error "Data file not found: $DATA_FILE"; exit 1; }
[ -d "$MODEL_PATH" ] || { print_error "Model not found: $MODEL_PATH"; exit 1; }

rm -rf "$OUTPUT_DIR"
mkdir -p "$OUTPUT_DIR"

print_status "Input:  $DATA_FILE"
print_status "Model:  $MODEL_PATH"
print_status "Output: $OUTPUT_DIR"

check_elements() {
    for tool in gst-launch-1.0 gst-inspect-1.0; do
        command -v "$tool" >/dev/null 2>&1 || {
            print_error "$tool not found in PATH"
            exit 1
        }
    done
    for elem in videoconvert CDG00Src "$DETECT_ELEM" "$SINK_ELEM"; do
        if ! gst-inspect-1.0 "$elem" &>/dev/null; then
            print_error "Missing required element: $elem"
            exit 1
        fi
    done
    print_success "All required elements found."
}

run_pipeline() {
    local pipeline="CDG00Src location=${DATA_FILE} \
        image-height=4096 stride-lines=128 fps=30 do-timestamp=true \
        ! videoconvert \
        ! ${DETECT_ELEM} yolo-type=1 \
            model-path=${MODEL_PATH} \
            nms-threshold=0.3 \
            confidence-threshold=0.6 \
            draw-detections=false \
        ! ${SINK_ELEM} output-directory=${OUTPUT_DIR} log-file=${LOG_FILE}"

    print_status "Launching pipeline:"
    print_status "$pipeline"

    if gst-launch-1.0 -e $pipeline; then
        print_success "Pipeline finished."
    else
        print_error "gst-launch failed!"
        return 1
    fi
}

verify_output() {
    local log_path="${OUTPUT_DIR}/${LOG_FILE}"
    local crops_dir="${OUTPUT_DIR}/crops"

    if [ ! -s "$log_path" ]; then
        print_error "Timing log missing or empty: $log_path"
        return 1
    fi
    print_success "Timing log created: $log_path"

    local crop_count=0
    if [ -d "$crops_dir" ]; then
        crop_count=$(find "$crops_dir" -type f \( -name '*.png' -o -name '*.jpg' \) 2>/dev/null | wc -l | tr -d ' ')
    fi

    if grep -q 'detect_count=0' "$log_path" && [ "$crop_count" -eq 0 ]; then
        print_warning "No detections in this run (log shows detect_count=0)."
    elif [ "$crop_count" -gt 0 ]; then
        print_success "Saved $crop_count detection crop(s) under $crops_dir"
    else
        print_warning "Log exists but no crop images found in $crops_dir"
    fi

    print_status "Log preview (last 5 lines):"
    tail -n 5 "$log_path" | while read -r line; do
        print_status "  $line"
    done
}

main() {
    print_status "==== CDG00 Detect Crop Test ===="
    check_elements
    run_pipeline
    verify_output
    print_status "==== Test finished ===="
}

main "$@"
