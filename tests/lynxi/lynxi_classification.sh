#!/usr/bin/env bash
# Copyright (C) 2025 MSF Project
# Image Classification Pipeline Test Script

set -e  # Exit on any error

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

# Check if build directory exists
INSTALL_DIR="$PROJECT_ROOT/MSF_PLUGINS/$PLATFORM"
if [ ! -d "$INSTALL_DIR" ]; then
    print_error "Build directory not found: $INSTALL_DIR"
    print_error "Please run 'ninja -C builddir' first"
    exit 1
fi

export GST_PLUGIN_PATH="$INSTALL_DIR:$GST_PLUGIN_PATH"
print_status "GST_PLUGIN_PATH: $GST_PLUGIN_PATH"

export LD_LIBRARY_PATH=$INSTALL_DIR:$LD_LIBRARY_PATH
print_status "LD_LIBRARY_PATH: $LD_LIBRARY_PATH"

# Set up environment variables
export GST_DEBUG="*:WARNING,default:FIXME"
print_status "  GST_DEBUG: $GST_DEBUG"

# Test Config
INPUT_DIR="${PROJECT_ROOT}/data/cls"
OUTPUT_DIR="${PROJECT_ROOT}/output_classes"
MODEL_PATH="${PROJECT_ROOT}/data/efficientnet_onnx_normalize"
LABELS_FILE="${PROJECT_ROOT}/data/cls/classes.txt"

# Validate labels file
if [ ! -f "$LABELS_FILE" ]; then
    print_error "Labels file not found: $LABELS_FILE"
    exit 1
fi
LABEL_COUNT=$(wc -l < "$LABELS_FILE" | tr -d ' ')
print_status "Labels file: $LABELS_FILE ($LABEL_COUNT classes)"

# Clean output
rm -rf "$OUTPUT_DIR"
mkdir -p "$OUTPUT_DIR"

# Check elements
print_status "Checking GStreamer elements..."
if ! gst-inspect-1.0 ImgScanSrc &>/dev/null; then 
    print_error "ImgScanSrc not found. Please ensure plugin is loaded."
    exit 1
fi
if ! gst-inspect-1.0 ImgClassifier &>/dev/null; then 
    print_error "ImgClassifier not found. Please ensure plugin is loaded."
    exit 1
fi
if ! gst-inspect-1.0 ClassFileSink &>/dev/null; then 
    print_error "ClassFileSink not found. Please ensure plugin is loaded."
    exit 1
fi

print_success "All elements found."

# Run Pipeline
print_status "Running Image Classification Pipeline..."
print_status "Input: $INPUT_DIR"
print_status "Output: $OUTPUT_DIR"

# Note: We assume 'videoconvert' is needed to ensure format compatibility if src and filter mismatch
PIPELINE="ImgScanSrc directory=${INPUT_DIR} recursive=true extensions=jpg,png,jpeg ! \
          videoconvert ! \
          ImgClassifier model-path=${MODEL_PATH} labels-file=${LABELS_FILE} ! \
          ClassFileSink output-directory=${OUTPUT_DIR} preserve-path=false"

print_status "Pipeline command:"
print_status "  $PIPELINE"
print_status ""

# Run pipeline with verbose output for debugging
print_status "Starting pipeline execution..."
gst-launch-1.0 -e $PIPELINE 2>&1 | tee "${OUTPUT_DIR}/pipeline.log" || {
    print_error "Pipeline failed. Check log: ${OUTPUT_DIR}/pipeline.log"
    exit 1
}

print_success "Pipeline finished."
print_status ""
print_status "Results:"
print_status "  Output directory: $OUTPUT_DIR"
print_status "  Log file: ${OUTPUT_DIR}/pipeline.log"

# Check output results
OUTPUT_COUNT=$(find "$OUTPUT_DIR" -mindepth 2 -type f -name "*.jpg" -o -name "*.png" -o -name "*.jpeg" 2>/dev/null | wc -l | tr -d ' ')
if [ "$OUTPUT_COUNT" -gt 0 ]; then
    print_success "Found $OUTPUT_COUNT classified images in output directory"
    print_status ""
    print_status "Output structure:"
    find "$OUTPUT_DIR" -mindepth 1 -maxdepth 1 -type d | while read -r class_dir; do
        class_name=$(basename "$class_dir")
        class_count=$(find "$class_dir" -type f | wc -l | tr -d ' ')
        print_status "  Class $class_name: $class_count images"
    done
else
    print_warning "No classified images found in output directory"
fi

