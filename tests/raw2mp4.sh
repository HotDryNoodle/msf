#!/usr/bin/env bash
# raw2mp4.sh  —— 裸流转 MP4（H.264，4:2:0，Windows 默认播放器可播）
# 用法：./raw2mp4.sh <pix_fmt> <width> <height> <fps> <in.raw> [out.mp4]

set -e
[[ $# -lt 5 ]] && {
  echo "Usage: $0 <pix_fmt> <width> <height> <fps> <in.raw> [out.mp4]"
  echo "  pix_fmt : gray rgb24 rgba bgr24 …（ffmpeg rawvideo 支持的格式）"
  echo "  out.mp4 : 可选，默认 in.raw 同名替换扩展名"
  exit 1
}

FMT=$1; W=$2; H=$3; FPS=$4; IN=$5
OUT=${6:-${IN%.*}.mp4}

ffmpeg -f rawvideo -pix_fmt "$FMT" -s ${W}x${H} -r "$FPS" -i "$IN" \
       -c:v libx264 -preset fast -crf 18 \
       -vf format=yuv420p -movflags +faststart -fflags +genpts \
       "$OUT"

echo "Done → $OUT"