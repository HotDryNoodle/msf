# MSF Filter Elements Build Configuration
# ===== Filter插件构建配置 =====
plugin_name = 'msffilters'


# ===== 依赖关系 =====
filter_deps = [
    msf_dependencies['gst_dep'],
    msf_dependencies['gst_base_dep'],
    msf_dependencies['gst_video_dep'],
    msf_dependencies['opencv_dep'],
    module_dependencies['msf_public_dep']  # Direct access - fail fast if not found (includes spdlog)
]

# ===== 源码组织 =====
filter_sources = files([
    'algorithm_factory.cpp',
    'algorithm_element.cpp', 
    'plugin_init.cpp'
])

# DeepSort源文件
deepsort_sources = files([
    # '../unit/deepsort/deepsort.cpp',
    '../unit/deepsort/tracker.cpp',
    '../unit/deepsort/track.cpp',
    '../unit/deepsort/kalmanfilter.cpp',
    '../unit/deepsort/linear_assignment.cpp',
    '../unit/deepsort/nn_matching.cpp',
    '../unit/deepsort/model.cpp',
    '../unit/deepsort/hungarianoper.cpp',
    '../unit/deepsort/munkres.cpp'
])

processor_sources = files([
    'image_filter_test_processor.cpp',
    'attch_meta_cdg00_processor.cpp'
])

# Platform-agnostic meta-based DeepSort
processor_sources += files([
    'deepsort_processor.cpp'
]) + deepsort_sources

# Ensure Eigen dependency for DeepSort
if not filter_deps.contains(msf_dependencies['eigen_dep'])
    filter_deps += [msf_dependencies['eigen_dep']]
endif

# MPS 编译选项
if  project_config.has('MPS_SUPPORT') and project_config.get('MPS_SUPPORT') and \
    project_config.has('HAVE_OPENCV') and project_config.get('HAVE_OPENCV') and \
    project_config.has('HAVE_EIGEN')  and project_config.has('HAVE_EIGEN')  
    processor_sources += files([
        'yolov8_mps_processor.cpp',
        'deepsort_mps_processor.cpp',
        'classifier_mps_processor.cpp',
        'yoloseg_mps_processor.cpp'
    ])

    # 添加必要的依赖（确保不重复添加）
    if not filter_deps.contains(msf_dependencies['pytorch_dep'])
        filter_deps += [msf_dependencies['pytorch_dep']]
    endif
    filter_deps += [msf_dependencies['eigen_dep']]
    
    message('YoloV8 & DeepSort MPS processor enabled')

endif

# Lynxi处理器（条件编译）
if  project_config.has('HAVE_LYNXI') and project_config.get('HAVE_LYNXI') and \
    project_config.has('HAVE_OPENCV') and project_config.get('HAVE_OPENCV') and \
    project_config.has('HAVE_EIGEN')  and project_config.get('HAVE_EIGEN')
    processor_sources += files([
        'yolox_lynxi_processor.cpp',
        'deepsort_lynxi_processor.cpp',
        'classifier_lynxi_processor.cpp',
        'yoloseg_lynxi_processor.cpp'

    ])

    # 添加必要的依赖（确保不重复添加）
    if not filter_deps.contains(msf_dependencies['lynxi_dep'])
        filter_deps += [msf_dependencies['lynxi_dep']]
    endif
    filter_deps += [msf_dependencies['eigen_dep']]
    filter_deps += dependency('threads')
    message('YoloVx & DeepSort Lynxi processor enabled')
endif

all_sources = filter_sources + processor_sources

# ===== 编译选项配置 =====
filter_c_args = common_c_args + [
    '-DPACKAGE="MSF"',
    '-DPLUGIN_NAME=@0@'.format(plugin_name),
    '-DVERSION=@0@'.format(project_config.get('MSF_VERSION_STRING')),
    '-DPROJECT_NAME="MSF-PROJECT"',
]

filter_cpp_args = common_cpp_args + [
    '-DPACKAGE="MSF"',
    '-DPLUGIN_NAME=@0@'.format(plugin_name),
    '-DVERSION=@0@'.format(project_config.get('MSF_VERSION_STRING')),
    '-DPROJECT_NAME="MSF-PROJECT"',
]

# ===== 第三方库警告抑制 =====
# 检查是否包含LibTorch依赖
has_libtorch = project_config.has('HAVE_LIBTORCH') and project_config.get('HAVE_LIBTORCH')

if has_libtorch
    # LibTorch 警告抑制选项
    libtorch_warning_suppressions = [
        '-Wno-unused-parameter',      # 抑制未使用参数警告
        '-Wno-unused-variable',       # 抑制未使用变量警告
        '-Wno-unused-function',       # 抑制未使用函数警告
        '-Wno-unused-private-field',  # 抑制未使用私有字段警告
        '-Wno-unused-lambda-capture', # 抑制未使用的lambda捕获警告
        '-Wno-unused-local-typedef',  # 抑制未使用本地类型定义警告
        '-Wno-unused-const-variable', # 抑制未使用的常量变量警告
        '-Wno-unused-but-set-variable', # 抑制已设置但未使用的变量警告
        '-Wno-missing-field-initializers', # 抑制字段初始化器缺失警告
        '-Wno-sign-compare',          # 抑制符号比较警告
        '-Wno-type-limits',           # 抑制类型限制警告
        '-Wno-unused-template',       # 抑制未使用模板警告
        '-Wno-unused-member-function', # 抑制未使用成员函数警告
    ]

    # 为包含LibTorch的目标添加警告抑制选项
    filter_cpp_args += libtorch_warning_suppressions
    message('为 filter 模块启用 LibTorch 警告抑制')
endif
# ===== 构建目标 =====

msf_filters_lib = library('gst' + plugin_name,
    all_sources,
    c_args: filter_c_args,
    cpp_args: filter_cpp_args,
    include_directories: [
        config_inc,
        include_directories('.'),
        include_directories('../public'),
        include_directories('../unit/deepsort')
    ],
    dependencies: filter_deps,
    install: true,
    install_dir: join_paths(meson.project_source_root(), 
                           project_config.get('PLUGINS_INSTALL_DIR').strip('"')),
    install_rpath : host_machine.system() == 'darwin' ? '@loader_path' : '$ORIGIN'
)
# ===== 依赖导出 =====
msf_filters_dep = declare_dependency(
    link_with: msf_filters_lib,
    include_directories: include_directories('.'),
    dependencies: filter_deps
)

# 注册到模块依赖
module_dependencies += {'msf_filters_dep': msf_filters_dep}
