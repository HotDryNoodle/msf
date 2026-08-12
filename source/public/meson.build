public_sources = [
#   'msf_meta_base.c',
  'property_system.cpp',
  'unit.cpp',
  'meta/meta_factory.cpp',
  'meta/meta_rs_image_impl.cpp',
  'meta/meta_tracking_impl.cpp',
  'meta/meta_image_dir.cpp',
  'meta/meta_classification.cpp',
  'meta/meta_cdg00_impl.cpp',
  'meta/meta_detect.cpp',
  'meta/meta_infer_timing.cpp',
  'meta/meta_cls_feature.cpp',
  # Logger 模块
  'logger/log_category.cpp',
  'logger/log_category_registry.cpp',
  'logger/msf_logger.cpp',
  'logger/gst_log_bridge.cpp',
  'logger/predefined_categories.cpp',
  'logger/logger_auto_init.cpp'
]

public_headers = [
#   'msf_meta_base.h',
  'msf_export.hpp',
  'property_system.hpp',
  'unit.hpp',
  'meta/msf_meta.hpp',
  'meta/meta_factory.hpp',
  'meta/meta_rs_image_impl.hpp',
  'meta/meta_tracking_impl.hpp',
  'meta/meta_image_dir.hpp',
  'meta/meta_classification.hpp',
  'meta/meta_cdg00_impl.hpp',
  'meta/meta_detect.hpp',
  'meta/meta_infer_timing.hpp',
  'meta/meta_cls_feature.hpp',
  # Logger 模块
  'logger/log_category.hpp',
  'logger/log_category_registry.hpp',
  'logger/msf_logger.hpp',
  'logger/gst_log_bridge.hpp',
  'logger/predefined_categories.hpp'
]

# 检测是否为 Windows 平台
is_windows = host_machine.system() == 'windows'

# Windows 特定的编译选项：定义 MSF_PUBLIC_BUILDING 以导出符号
msf_public_c_args = ['-DPACKAGE="MSF"', '-DVERSION="1.0"']
msf_public_cpp_args = ['-DPACKAGE="MSF"', '-DVERSION="1.0"']
msf_public_link_args = []
if is_windows
    # MSVC 需要 /D 定义宏，GCC/Clang 在 Windows 上使用 -D
    if meson.get_compiler('cpp').get_id() == 'msvc'
        msf_public_cpp_args += ['/DMSF_PUBLIC_BUILDING']
    else
        msf_public_cpp_args += ['-DMSF_PUBLIC_BUILDING']
    endif
elif host_machine.system() == 'darwin'
    # 设置 install_name 为 @rpath/ 格式，实现可移植性
    msf_public_link_args += ['-Wl,-install_name,@rpath/libmsfpublic.dylib']
endif

# Build as shared library (动态库) - 确保全局对象构造函数自动执行，完成 meta 类型注册
msf_public_lib = shared_library('msfpublic',
  public_sources,
  c_args : msf_public_c_args,
  cpp_args : msf_public_cpp_args,
  link_args : msf_public_link_args,
  include_directories : include_directories('.', 'logger'),
  dependencies : [
        msf_dependencies['gst_dep'], 
        msf_dependencies['gst_base_dep'], 
        msf_dependencies['gst_video_dep'],
        msf_dependencies['opencv_dep'],
        msf_dependencies['fmt_dep'],      # 显式添加 fmt 依赖，确保版本一致性
        msf_dependencies['spdlog_dep']
    ],
  install : true,
  install_dir : join_paths(meson.project_source_root(), 
                           project_config.get('PLUGINS_INSTALL_DIR').strip('"')),
  install_rpath : host_machine.system() == 'darwin' ? '@loader_path' : '$ORIGIN'
)

# Dependency object for other modules
msf_public_dep = declare_dependency(
  link_with : msf_public_lib,
  include_directories : include_directories('.', 'logger'),
  sources : public_headers,
  dependencies : [
    msf_dependencies['fmt_dep'],      # 传递 fmt 依赖
    msf_dependencies['spdlog_dep']    # 传递 spdlog 依赖
  ]
)

# 注册到模块依赖
module_dependencies += {'msf_public_dep': msf_public_dep}