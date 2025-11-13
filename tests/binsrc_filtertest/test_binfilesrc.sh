#!/usr/bin/env bash

# MSF msfsrc Display Test Script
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

# Check if build directory exists
BUILD_DIR="$PROJECT_ROOT/builddir"
if [ ! -d "$BUILD_DIR" ]; then
    print_error "Build directory not found: $BUILD_DIR"
    print_error "Please run 'ninja -C builddir' first"
    exit 1
fi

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

# Set up environment variables
export GST_PLUGIN_PATH="$BUILD_DIR/source/filter:$BUILD_DIR/source/src:$GST_PLUGIN_PATH"
export GST_DEBUG="*:WARNING,msfsrc:4,rsrawsrc:3"

print_status "Environment variables set:"
print_status "  GST_PLUGIN_PATH: $GST_PLUGIN_PATH"
print_status "  GST_DEBUG: $GST_DEBUG"

# Function to test msfsrc with display
test_msfsrc_display() {
    local current_offset="$1"
    local stride_offset="$2"
    local file_format="$3"
    
    print_status "Testing msfsrc with display:"
    print_status "  Current offset: $current_offset"
    print_status "  Stride offset: $stride_offset"
    print_status "  File format: $file_format"
    
    local pipeline="msfsrc location=$DATA_FILE current-offset=$current_offset stride-offset=$stride_offset file-format=$file_format ! videoconvert ! videoscale ! autovideosink sync=false"
    
    print_status "Pipeline: $pipeline"
    print_status "Press Ctrl+C to stop the pipeline"
    
    # Run the pipeline
    gst-launch-1.0 $pipeline
}

# Main function
main() {
    print_status "Starting msfsrc Display Test..."
    echo
    
    # Check if gst-launch-1.0 is available
    if ! command -v gst-launch-1.0 &> /dev/null; then
        print_error "gst-launch-1.0 not found. Please install GStreamer development tools."
        exit 1
    fi
    
    # Check if msfsrc plugin is available
    if ! gst-inspect-1.0 msfsrc > /dev/null 2>&1; then
        print_error "msfsrc plugin not found. Please ensure it's compiled and available."
        exit 1
    fi
    
    print_success "msfsrc plugin found and ready for testing"
    echo
    
    # Run display test with default parameters
    test_msfsrc_display 0 103168 1
}

# Run main function
main "$@"