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
PLATFORM="$(uname -s)-$(uname -m)"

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

# Test Config
INPUT_DIR="${PROJECT_ROOT}/data/classification"
OUTPUT_DIR="${PROJECT_ROOT}/output_classes"
MODEL_PATH="${PROJECT_ROOT}/data/mobilenet/mobilenet_v2.torchscript"
LABELS_FILE="${PROJECT_ROOT}/data/mobilenet/imagenet_classes.txt"

# Validate input files
if [ ! -d "$INPUT_DIR" ]; then
    print_error "Input directory not found: $INPUT_DIR"
    print_status "Please ensure test images are in: $INPUT_DIR"
    exit 1
fi

# Count test images
IMAGE_COUNT=$(find "$INPUT_DIR" -maxdepth 1 -type f \( -name "*.jpg" -o -name "*.png" -o -name "*.jpeg" \) 2>/dev/null | wc -l | tr -d ' ')
if [ "$IMAGE_COUNT" -eq 0 ]; then
    print_error "No test images found in: $INPUT_DIR"
    print_status "Please add test images (jpg/png/jpeg) to the input directory"
    exit 1
fi
print_status "Found $IMAGE_COUNT test images in input directory"

# Validate model file
if [ ! -f "$MODEL_PATH" ]; then
    print_error "Model file not found: $MODEL_PATH"
    exit 1
fi
print_status "Model file: $MODEL_PATH"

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
PIPELINE="ImgScanSrc directory=${INPUT_DIR} recursive=false extensions=jpg,png,jpeg ! \
          videoconvert ! \
          ImgClassifier model-path=${MODEL_PATH} labels-file=${LABELS_FILE} input-size=224 use-mps=true ! \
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

