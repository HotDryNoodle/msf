#!/bin/bash

# Simple MSF Demuxer Plugin Test
# 快速验证 msfdemuxer 插件功能
export MSF_PLUGINS_DIR=/Users/hotdrynoodle/Program_cplusplus/msf/MSF_PLUGINS/darwin-aaarch64
export MSF_ROOT_DIR=/Users/hotdrynoodle/Program_cplusplus/msf
# 设置环境
export GST_PLUGIN_PATH=$MSF_PLUGINS_DIR

# 开启调试日志
# export GST_DEBUG=msfdemuxer:5，GST_EVENT:5
export GST_DEBUG="msfdatsrc:3,msfdemuxer:3,*clock*:4,*sync*:4"

# 数据文件路径
DATA_FILE="$MSF_ROOT_DIR/data/20250404142111_A1_0.dat"
#DATA_FILE="/home/hot/MSF/data/A2-temp.dat"
# 检查数据文件是否存在
if [ ! -f "$DATA_FILE" ]; then
    echo "Error: Data file $DATA_FILE not found!"
    echo "Please check the file path."
    exit 1
fi

# 获取文件大小
FILE_SIZE=$(stat -c%s "$DATA_FILE")
echo "📁 Data file size: $FILE_SIZE bytes"

# 参数配置 (基于6448字节行大小的计算)
WIDTH_P=4096
WIDTH_C=1024
PIXEL_DEPTH=10
FRAME_LINES=4096
LINE_SIZE=6448
STRIDE_LINE=4096
OUTPUT_PARAMS=true
OUTPUT_CHANNEL_P=false
OUTPUT_CHANNEL_C=true

# 运行简单测试
echo ""
echo "🚀 Running simple test pipeline..."

# 使用较小的blocksize，避免超过文件大小
BLOCKSIZE=65536  # 64KB blocks

PIPELINE="gst-launch-1.0 -v \
  msfdatsrc location=\"$DATA_FILE\" \
    each-line-data-size=$LINE_SIZE \
    frame-lines=$FRAME_LINES \
    stride-line=32 \
  ! msfdemuxer name=demux \
    width=$WIDTH_P \
    height=$WIDTH_P \
    fps-n=30 \
    fps-d=1 \
  demux.video_src ! queue ! videoconvert ! videoscale ! video/x-raw,width=1024,height=1024 ! autovideosink  \
  demux.param_src ! queue ! fakesink dump=false silent=true"

echo "Pipeline: $PIPELINE"
echo ""

# 运行测试
eval $PIPELINE

# 检查结果
if [ $? -eq 0 ]; then
    echo ""
    echo "✅ Test completed successfully!"
    echo "�� Plugin: msfdemuxer"
    echo "📁 Test file: $DATA_FILE"
    echo "⚙️  Configuration: ${WIDTH_P}x${WIDTH_P}, 1/1 fps, 10bit"
else
    echo ""
    echo "❌ Test failed!"
    echo "Check the error messages above."
fi

echo "🎉 Simple test completed!"
