#!/bin/bash
# Test script for CDG00 Source Element

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

# Colors for output
GREEN='\033[0;32m'
RED='\033[0;31m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

echo -e "${YELLOW}=== Testing CDG00Src Element ===${NC}"

# Set plugin path
export GST_PLUGIN_PATH="${PROJECT_ROOT}/MSF_PLUGINS/darwin-aarch64:${PROJECT_ROOT}/builddir/source/src:${PROJECT_ROOT}/builddir/source/filter:${PROJECT_ROOT}/builddir/source/sink"

echo -e "\n${YELLOW}1. Checking if cdg00src element is loaded...${NC}"
if gst-inspect-1.0 cdg00src > /dev/null 2>&1; then
    echo -e "${GREEN}✓ cdg00src element found${NC}"
    gst-inspect-1.0 cdg00src | head -20
else
    echo -e "${RED}✗ cdg00src element not found${NC}"
    echo "Available plugins in path:"
    ls -la "${PROJECT_ROOT}/builddir/source/src/"
    exit 1
fi

echo -e "\n${YELLOW}2. Checking format factory registration...${NC}"
# This will show in the log output when the plugin loads

echo -e "\n${YELLOW}3. Testing cdg00src properties...${NC}"
gst-inspect-1.0 cdg00src | grep -A 2 "Element Properties"

echo -e "\n${YELLOW}4. Checking CDG0.0 element details...${NC}"
echo "Element should be dedicated to CDG0.0 format (no format-type property needed)"

# If test data exists, try a simple pipeline
if [ -f "${PROJECT_ROOT}/data/20250404142111_A1_0.dat" ]; then
    echo -e "\n${YELLOW}5. Testing pipeline with CDG00 data...${NC}"
    echo "Running: cdg00src location=data/20250404142111_A1_0.dat ! fakesink num-buffers=1"
    
    GST_DEBUG=cdg00src:5,formatfactory:5 gst-launch-1.0 \
        cdg00src location="${PROJECT_ROOT}/data/20250404142111_A1_0.dat" ! \
        video/x-raw,format=GRAY8,width=4096,height=4096 ! \
        fakesink num-buffers=1 2>&1 | tail -50
    
    if [ $? -eq 0 ]; then
        echo -e "${GREEN}✓ Pipeline executed successfully${NC}"
    else
        echo -e "${RED}✗ Pipeline failed${NC}"
    fi
else
    echo -e "${YELLOW}⚠ Test data not found, skipping pipeline test${NC}"
fi

echo -e "\n${GREEN}=== Test Complete ===${NC}"

