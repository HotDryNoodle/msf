# --------------- run-msf-test.ps1 ---------------
# 快速验证 msfdemuxer 插件功能（Windows 版）

# 1. 路径配置
$env:MSF_PLUGINS_DIR = "D:/c_plusplus/msf/MSF_PLUGINS/WINDOWS"
$env:MSF_ROOT_DIR    = "D:/c_plusplus/msf"
$env:GST_PLUGIN_PATH = $env:MSF_PLUGINS_DIR

# 2. 调试日志
$env:GST_DEBUG = "msfdatsrc:3,msfdemuxer:3,*clock*:4,*sync*:4"

# 3. 数据文件
$DATA_FILE = "$env:MSF_ROOT_DIR/data/20250404142111_A1_0.dat"
if (-not (Test-Path $DATA_FILE)) {
    Write-Host "❌ 数据文件不存在：$DATA_FILE" -ForegroundColor Red
    exit 1
}
Write-Host "DATA_FILE=$DATA_FILE"

# 4. 文件大小（仅做展示）
$FILE_SIZE = (Get-Item $DATA_FILE).Length
Write-Host "📁 数据文件大小：$FILE_SIZE 字节"

# 5. 参数
$WIDTH_P  = 4096
$HEIGHT   = 4096
$LINE_SZ  = 6448
$FRAME_LN = 4096
$BLOCKSZ  = 65536

# 6. 构造 pipeline（方案2：数组 + -join）
$PIPELINE = @(
    "gst-launch-1.0 -v"
    "msfdatsrc location=`"$DATA_FILE`""
        "each-line-data-size=$LINE_SZ"
        "frame-lines=$FRAME_LN"
        "stride-line=64 !"
    "msfdemuxer name=demux"
        "width=$WIDTH_P"
        "height=$HEIGHT"
        "fps-n=30 fps-d=1"
    "demux.video_src ! queue ! videoconvert ! videoscale ! video/x-raw,width=1024,height=1024" 
        "! autovideosink  sync=false"

    "demux.param_src ! queue ! fakesink dump=false silent=true"
) -join " "

# 7. 运行
Write-Host "`n🚀 开始运行测试管道..."
cmd /c $PIPELINE
# -----------------------------------------------