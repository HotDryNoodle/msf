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
    aarch64|arm64)  ARCH=aarch64 ;;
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
print_status "LD_LIBRARY_PATH: $LD_LIBRARY_PATH"

# Set up environment variables
export GST_DEBUG="*:WARNING,default:FIXME"
print_status "  GST_DEBUG: $GST_DEBUG"
export GST_TRACERS="proctime;interlatency;queuelevel"
export GST_SHARK_LOCATION=$PROJECT_ROOT/tests/cpu_only/trace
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
        --is-invert)
            
            ;;
        --type)

            ;;
        --threshold)
            
            ;;
        -h|--help)
            echo "Usage: $0 [OPTIONS]"
            echo "Options:"
            echo "  -f, --file FILE    Specify input data file (default: $DEFAULT_DATA_FILE)"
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
# Function to test msfsrc with imagefilter
test_msfsrc_imagefilter() {
    local image_height="$1"
    local stride_lines="$2"
    local threshold_value="$3"
    
    print_status "Testing CDG00Src with ImageFilterTest:"
    print_status "  Stride offset: $stride_offset"
    print_status "  Threshold value: $threshold_value"
    # ! ImageFilterTest threshold-value=100 invert-result=true threshold-type=1 \
    # ! CDG00Overlay font-scale=20 font-thickness=3 \

    local pipeline="CDG00Src location=$DATA_FILE image-height=$image_height stride-lines=$stride_lines fps=30 do-timestamp=true \
        ! CDG00Overlay font-scale=20 font-thickness=3 \
        ! videoscale ! video/x-raw,format=GRAY8,width=1024,height=1024,framerate=30/1 \
        ! videoconvert ! \
        filesink location=raw.gray"
    
    print_status "Pipeline: $pipeline"
    print_status "Press Ctrl+C to stop the pipeline"
    
    # Run the pipeline
    gst-launch-1.0 $pipeline
}

# Main function
main() {
    print_status "Starting msfsrc ImageFilter Test..."
    echo
    
    # Check if gst-launch-1.0 is available
    if ! command -v gst-launch-1.0 &> /dev/null; then
        print_error "gst-launch-1.0 not found. Please install GStreamer development tools."
        exit 1
    fi
    
    # Check if BinSrc plugin is available
    if ! gst-inspect-1.0 CDG00Src > /dev/null 2>&1; then
        print_error "CDG00Src plugin not found. Please ensure it's compiled and available."
        exit 1
    fi
    
    # Check if ImageFilterTest plugin is available
    if ! gst-inspect-1.0 ImageFilterTest > /dev/null 2>&1; then
        print_error "ImageFilterTest plugin not found. Please ensure it's compiled and available."
        exit 1
    fi
    
    print_success "CDG00Src and ImageFilterTest plugins found and ready for testing"
    echo
    
    # Run imagefilter test with default parameters
    test_msfsrc_imagefilter 4096 128 128
}

# Run main function
main "$@"
