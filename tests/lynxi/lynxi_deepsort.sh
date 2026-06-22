#!/usr/bin/env bash
# Copyright (C) 2025 MSF Project
# DeepSort Multi-Object Tracking Test Script

set -e  # Exit on any error

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

log_info()    { echo -e "${BLUE}[INFO]${NC} $1"; }
log_ok()      { echo -e "${GREEN}[OK]${NC} $1"; }
log_warn()    { echo -e "${YELLOW}[WARN]${NC} $1"; }
log_error()   { echo -e "${RED}[ERROR]${NC} $1"; }

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
log_info "Project root: $PROJECT_ROOT"

# Platform detection
case "$(uname -s)" in
    Linux*)  OS=linux ;;
    Darwin*) OS=darwin ;;
    *) log_error "Unsupported OS: $(uname -s)"; exit 1 ;;
esac

case "$(uname -m)" in
    x86_64|amd64)  ARCH=x86_64 ;;
    aarch64|arm64) ARCH=aarch64 ;;
    *) log_error "Unsupported arch: $(uname -m)"; exit 1 ;;
esac

PLATFORM="${OS}-${ARCH}"
INSTALL_DIR="$PROJECT_ROOT/MSF_PLUGINS/$PLATFORM"
export PLATFORM

if [ ! -d "$INSTALL_DIR" ]; then
    log_error "Build directory not found: $INSTALL_DIR"
    log_error "Please run 'ninja -C builddir' first"
    exit 1
fi

export GST_PLUGIN_PATH="$INSTALL_DIR:$GST_PLUGIN_PATH"
log_info "GST_PLUGIN_PATH: $GST_PLUGIN_PATH"

# Elements
DETECT_ELEM="DeepSortTracking"

export GST_DEBUG="*:WARNING"
log_info "GST_DEBUG: $GST_DEBUG"

export GST_TRACERS="proctime;interlatency;queuelevel"
export GST_SHARK_LOCATION=$PROJECT_ROOT/tests/lynxi/trace
log_info "GST_TRACERS: $GST_TRACERS"

# Defaults
DEFAULT_DETECT_MODEL="$PROJECT_ROOT/data/Net_V8_ONNX"
DEFAULT_FEATURE_MODEL="$PROJECT_ROOT/data/Net_REID"
DEFAULT_DATA_FILE="$PROJECT_ROOT/data/Hawaii_A2.dat"
OUTPUT_FILE="raw.gray"

DETECT_MODEL="$DEFAULT_DETECT_MODEL"
FEATURE_MODEL="$DEFAULT_FEATURE_MODEL"
DATA_FILE="$DEFAULT_DATA_FILE"

while [[ $# -gt 0 ]]; do
    case $1 in
        -m|--detect-model) DETECT_MODEL="$2"; shift 2 ;;
        -f|--file)         DATA_FILE="$2"; shift 2 ;;
        -o|--output)       OUTPUT_FILE="$2"; shift 2 ;;
        -h|--help)
            echo "Usage: $0 [options]"
            echo "  -m, --detect-model FILE   YOLOv8 torchscript path (default: $DEFAULT_DETECT_MODEL)"
            echo "  -f, --file FILE           Input video (default: $DEFAULT_DATA_FILE)"
            echo "  -o, --output FILE         Output mp4 (default: deepsort_output.mp4)"
            exit 0
            ;;
        *)
            log_error "Unknown option: $1"
            exit 1
            ;;
    esac
done

[ -f "$DATA_FILE" ] || { log_error "Input video not found: $DATA_FILE"; exit 1; }
[ -d "$DETECT_MODEL" ] || { log_error "Detect model not found: $DETECT_MODEL"; exit 1; }
[ -d "$FEATURE_MODEL" ] || { log_error "FEATURE_MODEL model not found: $FEATURE_MODEL"; exit 1; }

log_info "Input video: $DATA_FILE"
log_info "Detect model: $DETECT_MODEL"
log_info "FEATURE_MODEL model: $FEATURE_MODEL"
log_info "Output: $OUTPUT_FILE"

check_elements() {
    for elem in qtdemux decodebin videoconvert x264enc qtmux filesrc filesink; do
        gst-inspect-1.0 "$elem" >/dev/null 2>&1 || { log_error "Missing element: $elem"; exit 1; }
    done
    for elem in "$DETECT_ELEM"; do
        gst-inspect-1.0 "$elem" >/dev/null 2>&1 || { log_error "Custom element not found: $elem"; exit 1; }
    done
    log_ok "All required elements found."
}

run_pipeline() {
    local pipeline="CDG00Src location=${DATA_FILE} \
        image-height=4096 stride-lines=128 fps=30 do-timestamp=true \
        ! videoconvert \
        ! ${DETECT_ELEM} detect-model-path=${DETECT_MODEL} \
                       feature-model-path=${FEATURE_MODEL} \
                       process-mode=cutter\
                       confidence-threshold=0.5 \
                       nms-threshold=0.3 \
                       max-cosine-distance=0.3 \
                       nn-budget=50 \
                       max-age=50 \
                       draw-tracks=true \
        ! videoscale ! video/x-raw,format=GRAY8,width=1024,height=1024,framerate=30/1 \
        ! videoconvert \
        ! filesink location=raw.gray"

    log_info "Launching pipeline:"
    log_info "$pipeline"
    if gst-launch-1.0 -e $pipeline; then
        if [[ -s "$OUTPUT_FILE" ]]; then
            log_ok "Tracking output created: $OUTPUT_FILE"
        else
            log_error "Pipeline ended but output file missing/empty!"
            return 1
        fi
    else
        log_error "gst-launch failed!"
        return 1
    fi
}

main() {
    log_info "==== Meta-based DeepSort test (MPS) ===="
    check_elements
    run_pipeline
    log_info "==== Test finished ===="
}

main "$@"


