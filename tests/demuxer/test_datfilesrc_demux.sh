#!/bin/bash

# MSF .dat file source and demux test script
# 测试 msfdatfilesrc ! msfdatdemux 的组合 (使用tee分流)

# 1. 设置插件路径
export GST_PLUGIN_PATH=/home/hot/MSF/build/plugins/dat_parser/

# 2. 开启调试日志 (msfdatdemux)
export GST_DEBUG=msfdatdemux:5

# 3. 数据文件路径
DATA_FILE="/home/hot/MSF/data/CDG-1_20250327223330_4036_A1.dat"

# 4. 检查数据文件是否存在
if [ ! -f "$DATA_FILE" ]; then
    echo "Error: Data file $DATA_FILE not found!"
    echo "Please check the file path."
    exit 1
fi

# 5. 参数配置 (基于6448字节行大小的计算)
PARAM_LEN=48
WIDTH_P=4096
WIDTH_C=1024
PIXEL_DEPTH=10
FRAME_LINES=4096
LINE_SIZE=6448
STRIDE_LINE=4096
OUTPUT_PARAMS=true
OUTPUT_CHANNEL_P=false
OUTPUT_CHANNEL_C=true


echo "Starting MSF .dat file source and demux test..."
echo "Data file: $DATA_FILE"
echo "msfdatfilesrc parameters:"
echo "  - each-line-data-size: $LINE_SIZE"
echo "  - frame-lines: $FRAME_LINES"
echo "  - stride-line: $STRIDE_LINE"
echo "msfdatdemux parameters:"
echo "  - param-len: $PARAM_LEN"
echo "  - width-p: $WIDTH_P"
echo "  - width-c: $WIDTH_C"
echo "  - pixel-depth: $PIXEL_DEPTH"

# 6. 运行测试管道 
PIPELINE="gst-launch-1.0 -v \
  msfdatfilesrc location=\"$DATA_FILE\" \
    each-line-data-size=$LINE_SIZE \
    frame-lines=$FRAME_LINES \
    stride-line=$STRIDE_LINE \
  ! msfdatdemux \
    param-len=$PARAM_LEN \
    width-p=$WIDTH_P \
    width-c=$WIDTH_C \
    pixel-depth=$PIXEL_DEPTH \
    frame-lines=$FRAME_LINES \
    output-params=$OUTPUT_PARAMS \
    output-channel-p=$OUTPUT_CHANNEL_P \
    output-channel-c=$OUTPUT_CHANNEL_C \
    name=demux"

# 添加参数分支（如果启用）
if [ "$OUTPUT_PARAMS" = true ]; then
  PIPELINE="$PIPELINE \
    demux.src_params ! queue ! fakesink name=params_sink dump=false silent=true"
fi

# 添加P通道分支（如果启用）
if [ "$OUTPUT_CHANNEL_P" = true ]; then
  PIPELINE="$PIPELINE \
    demux.src_channel_p ! queue ! fakesink name=channel_p_sink dump=false silent=true"
fi

# 添加C通道分支（如果启用）
if [ "$OUTPUT_CHANNEL_C" = true ]; then
  PIPELINE="$PIPELINE \
    demux.src_channel_c ! queue ! fakesink name=channel_c_sink dump=false silent=true"
fi
# 添加总控保底分支（防止所有输出都被禁用）
# PIPELINE="$PIPELINE \
#   demux.src ! identity ! fakesink name=master_sink"

# 运行管道
echo "Running pipeline:"
echo "$PIPELINE"
eval $PIPELINE