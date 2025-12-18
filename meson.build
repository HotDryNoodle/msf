project(
    'MSF',
    ['c', 'cpp'],
    version: '1.0.0',
    license: 'MIT',
    meson_version: '>= 1.6.0',
    default_options: ['warning_level=2', 'c_std=c99', 'cpp_std=c++17'],
)
#warning_level |   描述        |	对于 GCC/Clang (近似等价)   |	 对于 MSVC (近似等价)
#   0	       | 关闭所有警告   |	[] (无额外警告标志)	         |          [/W0]
#   1 (默认)   |基本且常用的警告 |	        -Wall       	    |       [/W3] (第三级警告)
#   2          |更多有价值的警告 | -Wall + -Wextra (或 -W)	    |       [/W4] (第四级警告)
#   3	       |启用所有警告    |   -Wall + -Wextra + 其他-Wxxx |	    [/Wall] (但通常不推荐使用)
#everything	(Meson 新版本) 启用编译器提供的几乎所有警告。	-Weverything (主要是 Clang)	类似于 [/Wall]

# ===== 全局配置对象 =====
# 获取当前时间戳的命令（适用于 Unix-like 系统）

# 查找可用的 Python 解释器
python = find_program('python3', 'python', required: false)
if python.found()
  timestamp_cmd = run_command(
    python,
    '-c',
    'from datetime import datetime; print(datetime.now().strftime("%Y-%m-%dT%H:%M:%S%z"))',
    check: false
  )
else
  # 回退方案：使用系统命令或其他方法
  timestamp_cmd = disabler()
endif

if timestamp_cmd.returncode() == 0
  build_timestamp = timestamp_cmd.stdout().strip()
else
  # 如果命令执行失败，使用一个回退值（例如构建开始的近似时间）
  build_timestamp = 'unknown'
endif
message('构建时间戳: ' + build_timestamp)

project_config = configuration_data(
    {
        'MSF_VERSION_MAJOR': meson.project_version().split('.')[0],
        'MSF_VERSION_MINOR': meson.project_version().split('.')[1],
        'MSF_VERSION_PATCH': meson.project_version().split('.')[2],
        'MSF_VERSION_STRING': '"@0@"'.format(meson.project_version()),
        'PROJECT_NAME': '"@0@"'.format(meson.project_name()),
        'BUILD_TIMESTAMP': '"@0@"'.format(build_timestamp),
        'IS_CROSS_BUILD': meson.is_cross_build(),
    },
)

# 平台检测
target_system = meson.is_cross_build() ? host_machine.system() : build_machine.system()
target_arch = meson.is_cross_build() ? host_machine.cpu_family() : build_machine.cpu_family()

project_config.set('TARGET_SYSTEM', '"@0@"'.format(target_system))
project_config.set('TARGET_ARCH', '"@0@"'.format(target_arch))

# 安装目录动态配置
plugins_install_dir = get_option('plugins_install_dir')
if plugins_install_dir == 'auto'
    plugins_install_dir = 'MSF_PLUGINS/@0@-@1@'.format(target_system, target_arch)
endif
project_config.set('PLUGINS_INSTALL_DIR', '"@0@"'.format(plugins_install_dir))

# ===== 依赖管理统一接口 =====
msf_dependencies = {}

# GStreamer依赖（必须）
gst_subproject = subproject('gstreamer', required: true)
if gst_subproject.found()
    msf_dependencies += {
        'gst_dep': gst_subproject.get_variable('gst_dep'),
        'gst_base_dep': gst_subproject.get_variable('gst_base_dep'),
        'gst_video_dep': gst_subproject.get_variable('gst_video_dep'),
    }
    project_config.set('HAVE_GSTREAMER', true)
    message('GStreamer依赖配置完成')
else
    error('GStreamer依赖未找到，请检查subprojects/gstreamer配置')
endif

# OpenCV依赖（条件性）
if get_option('enable_opencv')
    opencv_dep = dependency('opencv', required: true, fallback: ['opencv', 'opencv_dep'])
    if opencv_dep.found()
        msf_dependencies += {'opencv_dep': opencv_dep}
        project_config.set('HAVE_OPENCV', true)
        message('OpenCV依赖配置完成')
    else
        project_config.set('HAVE_OPENCV', false)
        warning('OpenCV依赖未找到')
    endif
else
    project_config.set('HAVE_OPENCV', false)
endif

# LibTorch依赖（条件性）  
if get_option('enable_libtorch')
    libtorch_subproject = subproject('libtorch', required: false)
    if libtorch_subproject.found()
        msf_dependencies += {'pytorch_dep': libtorch_subproject.get_variable('pytorch_dep')}
        project_config.set('HAVE_LIBTORCH', libtorch_subproject.get_variable('pytorch_found'))
        project_config.set('MPS_SUPPORT', libtorch_subproject.get_variable('mps_support'))
        message('LibTorch依赖配置完成')
    else
        project_config.set('HAVE_LIBTORCH', false)
        warning('LibTorch subproject未找到')
    endif
else
    project_config.set('HAVE_LIBTORCH', false)
endif

# Lynxi依赖（条件性）
if meson.is_cross_build() and get_option('enable_lynxi')
    lynxi_subproject = subproject('lynxi', required: true, 
                            default_options : [
                                'lyndeps_install_path=' + plugins_install_dir,
                            ])
    if lynxi_subproject.found()
        msf_dependencies += {'lynxi_dep': lynxi_subproject.get_variable('lynxi_dep')}
        project_config.set('HAVE_LYNXI', true)
        message('Lynxi依赖配置完成')
    else
        project_config.set('HAVE_LYNXI', false)
        warning('Lynxi依赖未找到')
    endif
else
    project_config.set('HAVE_LYNXI', false)
endif

# eigen（条件性）
eigen_dep = dependency('eigen3', required: true, fallback: ['eigen', 'eigen_dep'])
if eigen_dep.found()
    project_config.set('HAVE_EIGEN', true)
    msf_dependencies += {'eigen_dep': eigen_dep}
    message('Eigen依赖配置完成')
else
    project_config.set('HAVE_EIGEN', false)
    warning('Eigen依赖未找到')
endif

# fmt依赖（强制从源码构建，确保版本与 libtorch 一致为 11.2.0）
# 注意：不使用 dependency() 的 fallback，而是直接使用 subproject 强制从源码构建
fmt_subproject = subproject('fmt', 
    required: true,
    default_options: ['default_library=shared']
)
fmt_dep = fmt_subproject.get_variable('fmt_dep')
msf_dependencies += {'fmt_dep': fmt_dep}
project_config.set('HAVE_FMT', true)
message('fmt依赖配置完成 (版本: 11.2.0，从源码构建)')

# spdlog 依赖：统一用枚举模式控制 shared/static/header_only
spdlog_mode = get_option('spdlog_mode')  # 'shared' | 'static' | 'header_only'
spdlog_default_lib = spdlog_mode == 'shared' ? 'shared' : 'static'
spdlog_compile_library = spdlog_mode != 'header_only'

spdlog_subproject = subproject('spdlog',
    required: true,
    default_options: [
        'default_library=' + spdlog_default_lib,
        'compile_library=' + (spdlog_compile_library ? 'true' : 'false'),
        'external_fmt=enabled',
        'std_format=disabled',
        'tests=disabled'
    ]
)
spdlog_dep = spdlog_subproject.get_variable('spdlog_dep')
if spdlog_dep.found()
    msf_dependencies += {'spdlog_dep': spdlog_dep}
    project_config.set('HAVE_SPDLOG', true)
    project_config.set('SPDLOG_MODE', '"@0@"'.format(spdlog_mode))
    message('spdlog依赖配置完成 (mode: @0@)'.format(spdlog_mode))
else
    error('spdlog依赖未找到，日志系统需要此依赖')
endif

# ===== 全局配置文件生成 =====
configure_file(
    input: 'config.h.in',
    output: 'config.h',
    configuration: project_config,
    install: false,
)

# ===== 构建目标 =====
subdir('source')

# ===== 安装和打包 =====
if get_option('enable_packaging')
    subdir('packaging')
endif

# ===== 构建完成总结 =====
summary_info = {
  'Project' : meson.project_name(),
  'Version' : meson.project_version(),
  'Build Type' : get_option('buildtype'),
  'Cross Compilation' : meson.is_cross_build(),
  'Target' : '@0@-@1@'.format(target_system, target_arch),
  'Plugins Install Dir' : plugins_install_dir,
  'GStreamer' : msf_dependencies.has_key('gst_dep'),
  'OpenCV' : msf_dependencies.has_key('opencv_dep'),
  'LibTorch' : msf_dependencies.has_key('pytorch_dep'),
  'MPS Support' : project_config.has('MPS_SUPPORT'),
  'Lynxi' : msf_dependencies.has_key('lynxi_dep'),
  'spdlog' : msf_dependencies.has_key('spdlog_dep')
}

summary(summary_info, section: 'MSF构建配置')
