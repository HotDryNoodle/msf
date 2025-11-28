#!/usr/bin/env pwsh
# Copyright (C) 2025 MSF Project

$ErrorActionPreference = "Stop"  # Exit on any error

# Colors for output
$RED = 'Red'
$GREEN = 'Green'
$YELLOW = 'Yellow'
$BLUE = 'Blue'
$NC = 'White'

# Function to print colored output
function Print-Status {
    param([string]$message)
    Write-Host "[INFO] $message" -ForegroundColor $BLUE
}

function Print-Success {
    param([string]$message)
    Write-Host "[SUCCESS] $message" -ForegroundColor $GREEN
}

function Print-Warning {
    param([string]$message)
    Write-Host "[WARNING] $message" -ForegroundColor $YELLOW
}

function Print-Error {
    param([string]$message)
    Write-Host "[ERROR] $message" -ForegroundColor $RED
}

# Get the project root directory
$SCRIPT_DIR = Split-Path -Parent $MyInvocation.MyCommand.Path
$PROJECT_ROOT = Split-Path -Parent (Split-Path -Parent $SCRIPT_DIR)
Print-Status "Project root: $PROJECT_ROOT"

#-------- 1. 判定 OS --------
# 兼容 PowerShell 5.x 和 PowerShell Core 的OS检测方法
if ($PSVersionTable.PSVersion.Major -le 5) {
    # Windows PowerShell 5.x 或更早版本
    $OS = "windows"
} else {
    # PowerShell Core 6.0+
    if ($IsWindows) {
        $OS = "windows"
    } elseif ($IsLinux) {
        $OS = "linux" 
    } elseif ($IsMacOS) {
        $OS = "darwin"
    } else {
        # 备用检测方法
        $runtime = [System.Runtime.InteropServices.RuntimeInformation]::OSDescription
        if ($runtime -like "*Windows*") {
            $OS = "windows"
        } elseif ($runtime -like "*Linux*") {
            $OS = "linux"
        } elseif ($runtime -like "*Darwin*" -or $runtime -like "*macOS*") {
            $OS = "darwin"
        } else {
            Print-Error "Unsupported OS: $runtime"
            exit 1
        }
    }
}

#-------- 2. 判定 CPU 架构 --------
# 兼容的架构检测方法
if ($env:PROCESSOR_ARCHITECTURE -eq "AMD64" -or $env:PROCESSOR_ARCHITECTURE -eq "x64") {
    $ARCH = "x86_64"
} elseif ($env:PROCESSOR_ARCHITECTURE -eq "ARM64") {
    $ARCH = "aarch64"
} else {
    # 备用检测方法
    try {
        $sysInfo = Get-WmiObject -Class Win32_ComputerSystem | Select-Object -First 1
        if ($sysInfo.SystemType -like "*x64*") {
            $ARCH = "x86_64"
        } elseif ($sysInfo.SystemType -like "*ARM*") {
            $ARCH = "aarch64"
        } else {
            # 最后的手段，假设64位系统
            if ([Environment]::Is64BitOperatingSystem) {
                $ARCH = "x86_64"
            } else {
                Print-Error "Unsupported architecture: $($env:PROCESSOR_ARCHITECTURE)"
                exit 1
            }
        }
    } catch {
        # 如果所有方法都失败，默认使用 x86_64
        Print-Warning "Could not detect architecture precisely, defaulting to x86_64"
        $ARCH = "x86_64"
    }
}

#-------- 3. 组合成 PLATFORM --------
$PLATFORM = "$OS-$ARCH"
$env:PLATFORM = $PLATFORM

Write-Host "当前平台 -> $PLATFORM"

# Check if build directory exists
$INSTALL_DIR = "$PROJECT_ROOT\MSF_PLUGINS\$PLATFORM"
if (-not (Test-Path $INSTALL_DIR)) {
    Print-Error "Build directory not found: $INSTALL_DIR"
    Print-Error "Please run 'ninja -C builddir' first"
    exit 1
}

Print-Status "Environment variables set:"
# 保存现场
$orig_GST=$env:GST_PLUGIN_PATH
$orig_PATH=$env:PATH

# Set up environment variables
$env:GST_PLUGIN_PATH = $INSTALL_DIR
$env:PATH="$env:PATH;$INSTALL_DIR"
Print-Status "  GST_PLUGIN_PATH:$env:GST_PLUGIN_PATH"
Print-Status "  PATH: $env:PATH"

# Default data file - 使用正斜杠或转义反斜杠
$DEFAULT_DATA_FILE = "$PROJECT_ROOT/data/Hawaii_A1.dat"
$DATA_FILE = $DEFAULT_DATA_FILE

# Parse command line arguments
$i = 0
while ($i -lt $args.Count) {
    switch ($args[$i]) {
        "-f" { 
            $DATA_FILE = $args[$i + 1]
            $i += 2
        }
        "--file" { 
            $DATA_FILE = $args[$i + 1]
            $i += 2
        }
        "--is-invert" {
            # 参数处理
            $i += 1
        }
        "--type" {
            # 参数处理
            $i += 2
        }
        "--threshold" {
            # 参数处理
            $i += 2
        }
        "-h" { 
            Show-Help
            exit 0
        }
        "--help" { 
            Show-Help
            exit 0
        }
        default {
            Print-Error "Unknown option: $($args[$i])"
            Print-Error "Use -h or --help for usage information"
            exit 1
        }
    }
}

function Show-Help {
    Write-Host "Usage: $($MyInvocation.MyCommand.Name) [OPTIONS]"
    Write-Host "Options:"
    Write-Host "  -f, --file FILE    Specify input data file (default: $DEFAULT_DATA_FILE)"
    Write-Host "  -h, --help         Show this help message"
}

# Check if data file exists
if (-not (Test-Path $DATA_FILE)) {
    Print-Error "Data file not found: $DATA_FILE"
    Print-Error "Please ensure the data file exists"
    exit 1
}

Print-Status "Using data file: $DATA_FILE"

# Set up environment variables
$env:GST_DEBUG = "*:WARNING,CDG00Src:4,rsrawsrc:4,ImageFilterTest:3,basesrc:4"
Print-Status "  GST_DEBUG: $env:GST_DEBUG"

# Function to test msfsrc with imagefilter
function Test-MsfsrcImagefilter {
    param(
        [string]$image_height,
        [string]$stride_offset, 
        [string]$threshold_value
    )
    
    Print-Status "Testing CDG00Src with ImageFilterTest:"
    Print-Status "  Image Height: $image_height"
    Print-Status "  Stride offset: $stride_offset"
    Print-Status "  Threshold value: $threshold_value"
    
    # 修复路径问题：将反斜杠转换为正斜杠，或者使用转义
    $gst_data_file = $DATA_FILE -replace '\\', '/'
    
    $pipeline = "CDG00Src location=$gst_data_file image-height=$image_height stride-lines=$stride_offset do-timestamp=true " +
                "! CDG00Overlay font-scale=20 font-thickness=3 " +
                "! videoconvert ! videoscale ! autovideosink sync=false"
    
    Print-Status "Pipeline: $pipeline"
    Print-Status "Press Ctrl+C to stop the pipeline"
    
    # Run the pipeline
    try {
        # 使用数组传递参数，避免字符串解析问题
        $pipelineArgs = $pipeline.Split(' ')
        & gst-launch-1.0 @pipelineArgs
    } catch {
        Print-Error "Failed to execute pipeline: $_"
        exit 1
    }
}

# Main function
function Main {
    Print-Status "Starting CDG00Src ImageFilterTest Test..."
    Write-Host ""

    # Check if gst-launch-1.0 is available
    if (-not (Get-Command "gst-launch-1.0" -ErrorAction SilentlyContinue)) {
        Print-Error "gst-launch-1.0 not found. Please install GStreamer development tools."
        exit 1
    }
    
    # Check if CDG00Src plugin is available
    try {
        & gst-inspect-1.0 CDG00Src | Out-Null
        if ($LASTEXITCODE -ne 0) {
            throw "Command failed"
        }
    } catch {
        Print-Error "CDG00Src plugin not found. Please ensure it's compiled and available."
        exit 1
    }
    
    # Check if ImageFilterTest plugin is available
    try {
        & gst-inspect-1.0 ImageFilterTest | Out-Null
        if ($LASTEXITCODE -ne 0) {
            throw "Command failed"
        }
    } catch {
        Print-Error "ImageFilterTest plugin not found. Please ensure it's compiled and available."
        exit 1
    }
    
    Print-Success "CDG00Src and ImageFilterTest plugins found and ready for testing"
    Write-Host ""
    
    # Run imagefilter test with default parameters
    # Default: offset=0, stride=103168, format=CDG0_0(1), threshold=128
    Test-MsfsrcImagefilter -image_height "4096" -stride_offset "64" -threshold_value "128"

    # 还原（可选，严谨写法）
    $env:PATH            = $orig_PATH
    $env:GST_PLUGIN_PATH = $orig_GST
}

# Run main function
Main @args