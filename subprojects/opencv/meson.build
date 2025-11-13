# OpenCV Subproject Configuration
# Copyright (C) 2025 MSF Project

project('opencv_deps', 'c', 'cpp',
    license: 'BSD-3-Clause'
)

# 获取编译器对象
cc = meson.get_compiler('c')

# 查找OpenCV依赖
opencv_dep = dependency('opencv4', method: 'pkg-config' ,required: true)

if not opencv_dep.found()
    # 手动查找OpenCV (适用于Homebrew安装)
    opencv_homebrew_prefix = '/opt/homebrew'
    opencv_include_dirs = [
        opencv_homebrew_prefix / 'include/opencv4',
        opencv_homebrew_prefix / 'include'
    ]
    
    opencv_lib_dirs = [
        opencv_homebrew_prefix / 'lib'
    ]
    
    # 查找OpenCV核心库
    opencv_core_lib = cc.find_library('opencv_core', dirs: opencv_lib_dirs, required: false)
    opencv_imgproc_lib = cc.find_library('opencv_imgproc', dirs: opencv_lib_dirs, required: false)
    opencv_imgcodecs_lib = cc.find_library('opencv_imgcodecs', dirs: opencv_lib_dirs, required: false)
    opencv_highgui_lib = cc.find_library('opencv_highgui', dirs: opencv_lib_dirs, required: false)
    opencv_video_lib = cc.find_library('opencv_video', dirs: opencv_lib_dirs, required: false)
    opencv_videoio_lib = cc.find_library('opencv_videoio', dirs: opencv_lib_dirs, required: false)
    
    if (opencv_core_lib.found() and opencv_imgproc_lib.found() and 
        opencv_imgcodecs_lib.found() and opencv_highgui_lib.found() and
        opencv_video_lib.found() and opencv_videoio_lib.found())
        
        opencv_dep = declare_dependency(
            dependencies: [
                opencv_core_lib,
                opencv_imgproc_lib, 
                opencv_imgcodecs_lib,
                opencv_highgui_lib,
                opencv_video_lib,
                opencv_videoio_lib
            ],
            include_directories: include_directories(opencv_include_dirs)
        )
        opencv_found = true
        message('✅ OpenCV found manually (Homebrew installation)')
    else
        opencv_dep = dependency('', required: false)
        opencv_found = false
        warning('⚠️ OpenCV not found - computer vision features will be disabled')
    endif
else
    opencv_found = true
    message('✅ OpenCV found via pkg-config: @0@'.format(opencv_dep.version()))
endif

# 导出变量供父项目使用
opencv_version = opencv_found ? opencv_dep.version() : 'unknown'

# 构建总结
summary({
    'OpenCV Found': opencv_found,
    'OpenCV Version': opencv_version
}, section: 'OpenCV Dependencies')
