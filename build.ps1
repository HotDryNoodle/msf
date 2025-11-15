#!/usr/bin/env pwsh

# MSF 项目快速操作脚本
# 用于便捷地对 meson 工程项目进行 setup、compile、install 等操作

$ErrorActionPreference = "Stop"

# 项目根目录
$PROJECT_ROOT = Split-Path -Parent $MyInvocation.MyCommand.Definition
$BUILD_DIR = Join-Path $PROJECT_ROOT "builddir"
$CONFIG_DIR = Join-Path $PROJECT_ROOT "config"

# 颜色定义
$ESC = [char]27
$RED = "${ESC}[0;31m"
$GREEN = "${ESC}[0;32m"
$YELLOW = "${ESC}[1;33m"
$BLUE = "${ESC}[0;34m"
$NC = "${ESC}[0m" # No Color

# 日志函数
function log_info {
    Write-Host "$BLUE[INFO]$NC $($args -join ' ')" -ForegroundColor Blue
}

function log_success {
    Write-Host "$GREEN[SUCCESS]$NC $($args -join ' ')" -ForegroundColor Green
}

function log_warning {
    Write-Host "$YELLOW[WARNING]$NC $($args -join ' ')" -ForegroundColor Yellow
}

function log_error {
    Write-Host "$RED[ERROR]$NC $($args -join ' ')" -ForegroundColor Red
}

# 平台检测
function detect_platform {
    if ($IsWindows) {
        return "windows"
    } elseif ($IsLinux) {
        return "linux"
    } elseif ($IsMacOS) {
        return "darwin"
    } else {
        return "unknown"
    }
}

# 获取默认配置文件
function get_default_config {
    $platform = detect_platform
    $config_file = Join-Path $CONFIG_DIR "$platform.ini"
    
    if (Test-Path $config_file) {
        return $config_file
    } else {
        log_error "无法找到平台 '$platform' 的配置文件: $config_file"
        exit 1
    }
}

# 显示帮助信息
function show_help {
    $scriptName = ".\build.ps1"
    @"
MSF 项目快速操作脚本

用法: $scriptName <command> [options]

命令:
  setup [config_file]     - 设置构建环境
                          可选参数：配置文件路径（默认根据平台自动选择）
  compile                 - 编译项目
  install                 - 安装项目
  clean                   - 清理构建文件
  rebuild                 - 重新构建（相当于 clean + setup + compile）
  test                    - 运行测试
  run                     - 运行应用程序
  status                  - 显示项目状态
  list-configs           - 列出可用的配置文件

选项:
  -h, --help             - 显示此帮助信息
  -v, --verbose          - 详细输出
  --cross-file <file>    - 指定交叉编译配置文件
  --native-file <file>   - 指定本地编译配置文件

示例:
  $scriptName setup                                    # 使用默认配置设置
  $scriptName setup config/darwin.ini                 # 使用指定配置文件
  $scriptName setup --cross-file config/cross-lin-aarch64.ini  # 交叉编译设置
  $scriptName compile                                  # 编译项目
  $scriptName rebuild                                  # 完整重新构建
  $scriptName run                                      # 运行应用

"@
}

# 列出配置文件
function list_configs {
    log_info "可用的配置文件："
    if (Test-Path $CONFIG_DIR) {
        Get-ChildItem -Path $CONFIG_DIR -Filter "*.ini" | Sort-Object Name | ForEach-Object {
            $basename = $_.Name
            $platform = ""
            
            switch ($basename) {
                "darwin.ini" { $platform = "(macOS 本地)" }
                "linux.ini" { $platform = "(Linux 本地)" }
                "windows.ini" { $platform = "(Windows 本地)" }
                default { 
                    if ($basename -like "cross-*") {
                        $platform = "(交叉编译)"
                    } else {
                        $platform = ""
                    }
                }
            }
            
            Write-Host "  - $($_.FullName) $platform"
        }
    } else {
        log_error "配置目录不存在: $CONFIG_DIR"
    }
}

# 显示项目状态
function show_status {
    log_info "MSF 项目状态"
    Write-Host "===================="
    Write-Host "项目根目录: $PROJECT_ROOT"
    Write-Host "构建目录: $BUILD_DIR"
    Write-Host "配置目录: $CONFIG_DIR"
    Write-Host "当前平台: $(detect_platform)"
    
    try {
        $default_config = get_default_config
        Write-Host "默认配置: $default_config"
    } catch {
        Write-Host "默认配置: 未找到"
    }
    
    if (Test-Path $BUILD_DIR) {
        Write-Host "构建状态: 已初始化"
        if (Test-Path (Join-Path $BUILD_DIR "build.ninja")) {
            Write-Host "Ninja 文件: 存在"
        } else {
            Write-Host "Ninja 文件: 不存在"
        }
    } else {
        Write-Host "构建状态: 未初始化"
    }
    
    Write-Host "===================="
}

# Setup 函数
function cmd_setup {
    param(
        [string[]]$Arguments
    )
    log_info "解析参数: $($Arguments -join ' ')"
    
    $config_file = ""
    $cross_file = ""
    $native_file = ""
    $meson_args = @()
    $wipe = $false
    $reconfigure = $false
    
    # 解析参数 - 使用更简单的方法
    for ($i = 0; $i -lt $Arguments.Length; $i++) {
        $arg = $Arguments[$i]
        
        if ($arg -eq "--cross-file" -or $arg -eq "-c") {
            if ($i + 1 -lt $Arguments.Length) {
                $cross_file = $Arguments[$i + 1]
                $i++  # 跳过下一个参数
            } else {
                log_error "$arg 需要指定文件路径"
                exit 1
            }
        }
        elseif ($arg -eq "--native-file" -or $arg -eq "-n") {
            if ($i + 1 -lt $Arguments.Length) {
                $native_file = $Arguments[$i + 1]
                $i++  # 跳过下一个参数
            } else {
                log_error "$arg 需要指定文件路径"
                exit 1
            }
        }
        elseif ($arg -eq "--wipe" -or $arg -eq "-w") {
            $wipe = $true
        }
        elseif ($arg -eq "--reconfigure" -or $arg -eq "-r") {
            $reconfigure = $true
        }
        elseif ($arg -match "^-") {
            log_error "未知选项: $arg"
            exit 1
        }
        else {
            # 普通参数，作为配置文件路径
            if ($config_file -eq "") {
                $config_file = $arg
            } else {
                log_error "多余的参数: $arg"
                exit 1
            }
        }
    }
    
    # 确定使用的配置文件
    if ($cross_file -ne "") {
        if (-not (Test-Path $cross_file)) {
            log_error "交叉编译配置文件不存在: $cross_file"
            exit 1
        }
        $meson_args += "--cross-file", $cross_file
        log_info "使用交叉编译配置: $cross_file"
    } elseif ($native_file -ne "") {
        if (-not (Test-Path $native_file)) {
            log_error "本地配置文件不存在: $native_file"
            exit 1
        }
        $meson_args += "--native-file", $native_file
        log_info "使用本地配置: $native_file"
    } elseif ($config_file -ne "") {
        if (-not (Test-Path $config_file)) {
            log_error "配置文件不存在: $config_file"
            exit 1
        }
        $meson_args += "--native-file", $config_file
        log_info "使用配置文件: $config_file"
    } else {
        $config_file = get_default_config
        $meson_args += "--native-file", $config_file
        log_info "使用默认配置: $config_file"
    }
    
    # 如果构建目录已存在，询问是否重新配置
    if (Test-Path $BUILD_DIR) {
        log_warning "构建目录已存在，将重新配置..."
        # 添加 --wipe 或 --reconfigure 选项
        if ($wipe) {
            $meson_args += "--wipe"
            log_info "使用 --wipe 选项清空构建目录"
        } elseif ($reconfigure) {
            $meson_args += "--reconfigure"
            log_info "使用 --reconfigure 选项重新配置"
        } else {
            log_warning "构建目录已存在，没有正确setup的配置选项 --wipe or --reconfigure"
            exit 1
        }
    }
    
    Set-Location $PROJECT_ROOT
    log_info "正在设置构建环境..."
    
    $allArgs = @("setup") + $meson_args + @("$BUILD_DIR", ".")
    Write-Host "执行命令: meson $($allArgs -join ' ')"
    
    $process = Start-Process -FilePath "meson" -ArgumentList $allArgs -Wait -PassThru -NoNewWindow
    
    if ($process.ExitCode -eq 0) {
        log_success "构建环境设置完成"
    } else {
        log_error "构建环境设置失败"
        exit 1
    }
}

# Compile 函数
function cmd_compile {
    if (-not (Test-Path $BUILD_DIR)) {
        log_error "构建目录不存在，请先运行 setup"
        exit 1
    }
    
    Set-Location $PROJECT_ROOT
    log_info "正在编译项目..."
    
    $process = Start-Process -FilePath "meson" -ArgumentList @("compile", "-C", "$BUILD_DIR") -Wait -PassThru -NoNewWindow
    
    if ($process.ExitCode -eq 0) {
        log_success "编译完成"
    } else {
        log_error "编译失败"
        exit 1
    }
}

# Install 函数
function cmd_install {
    if (-not (Test-Path $BUILD_DIR)) {
        log_error "构建目录不存在，请先运行 setup"
        exit 1
    }
    
    Set-Location $PROJECT_ROOT
    log_info "正在安装项目..."
    
    $process = Start-Process -FilePath "meson" -ArgumentList @("install", "-C", "$BUILD_DIR") -Wait -PassThru -NoNewWindow
    
    if ($process.ExitCode -eq 0) {
        log_success "安装完成"
    } else {
        log_error "安装失败"
        exit 1
    }
}

# Clean 函数
function cmd_clean {
    if (Test-Path $BUILD_DIR) {
        log_info "正在清理构建目录..."
        Remove-Item -Recurse -Force $BUILD_DIR
        log_success "构建目录已清理"
    } else {
        log_info "构建目录不存在，无需清理"
    }
}

# Rebuild 函数
function cmd_rebuild {
    param(
        [string[]]$Arguments
    )
    
    log_info "开始重新构建..."
    cmd_clean
    cmd_setup -Arguments $Arguments
    cmd_compile
    log_success "重新构建完成"
}

# Test 函数
function cmd_test {
    if (-not (Test-Path $BUILD_DIR)) {
        log_error "构建目录不存在，请先运行 setup"
        exit 1
    }
    
    Set-Location $PROJECT_ROOT
    log_info "正在运行测试..."
    
    $process = Start-Process -FilePath "meson" -ArgumentList @("test", "-C", "$BUILD_DIR") -Wait -PassThru -NoNewWindow
    
    if ($process.ExitCode -eq 0) {
        log_success "测试完成"
    } else {
        log_error "测试失败"
        exit 1
    }
}

# Run 函数
function cmd_run {
    $run_script = Join-Path $PROJECT_ROOT "run.sh"
    if (-not (Test-Path $run_script)) {
        log_error "运行脚本不存在: run.sh"
        exit 1
    }
    
    log_info "正在运行应用程序..."
    Set-Location $PROJECT_ROOT
    
    if (Test-Path "run.ps1") {
        # 如果有 PowerShell 运行脚本，优先使用
        .\run.ps1
    } else {
        # 否则使用 bash 脚本（需要 WSL 或 Git Bash）
        & $run_script
    }
}

# 使用更简单的方法处理参数
if ($args.Count -eq 0) {
    show_help
    exit 1
}

$command = $args[0]
$remaining_args = @()

# 手动构建剩余参数数组，跳过第一个参数
for ($i = 1; $i -lt $args.Count; $i++) {
    $remaining_args += $args[$i]
}

log_info "命令: $command, 剩余参数: $($remaining_args -join ' ')"

switch ($command) {
    "setup" {
        cmd_setup -Arguments $remaining_args
    }
    "compile" {
        cmd_compile
    }
    "install" {
        cmd_install
    }
    "clean" {
        cmd_clean
    }
    "rebuild" {
        cmd_rebuild -Arguments $remaining_args
    }
    "test" {
        cmd_test
    }
    "run" {
        cmd_run
    }
    "status" {
        show_status
    }
    "list-configs" {
        list_configs
    }
    { $_ -in "-h", "--help" } {
        show_help
    }
    default {
        log_error "未知命令: $command"
        Write-Host ""
        show_help
        exit 1
    }
}