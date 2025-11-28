public_sources = [
#   'msf_meta_base.c',
  'property_system.cpp',
  'unit.cpp',
  'meta_factory.cpp',
  'meta_rs_image_impl.cpp',
  'meta_tracking_impl.cpp',
  'meta_image_dir.cpp',
  'meta_classification.cpp',
  'meta_cdg00_impl.cpp'
]

public_headers = [
#   'msf_meta_base.h',
  'msf_export.hpp',
  'property_system.hpp',
  'unit.hpp',
  'msf_meta.hpp',
  'meta_factory.hpp',
  'meta_rs_image_impl.hpp',
  'meta_tracking_impl.hpp',
  'meta_image_dir.hpp',
  'meta_classification.hpp',
  'meta_cdg00_impl.hpp'
]

# 检测是否为 Windows 平台
is_windows = host_machine.system() == 'windows'

# Windows 特定的编译选项：定义 MSF_PUBLIC_BUILDING 以导出符号
msf_public_c_args = ['-DPACKAGE="MSF"', '-DVERSION="1.0"']
msf_public_cpp_args = ['-DPACKAGE="MSF"', '-DVERSION="1.0"']
if is_windows
    # MSVC 需要 /D 定义宏，GCC/Clang 在 Windows 上使用 -D
    if meson.get_compiler('cpp').get_id() == 'msvc'
        msf_public_cpp_args += ['/DMSF_PUBLIC_BUILDING']
    else
        msf_public_cpp_args += ['-DMSF_PUBLIC_BUILDING']
    endif
endif

# Build as shared library (动态库) - 确保全局对象构造函数自动执行，完成 meta 类型注册
msf_public_lib = shared_library('msfpublic',
  public_sources,
  c_args : msf_public_c_args,
  cpp_args : msf_public_cpp_args,
  include_directories : include_directories('.'),
  dependencies : [
        msf_dependencies['gst_dep'], 
        msf_dependencies['gst_base_dep'], 
        msf_dependencies['gst_video_dep'],
        msf_dependencies['opencv_dep']
    ],
  install : true,
  install_dir : join_paths(meson.project_source_root(), 
                           project_config.get('PLUGINS_INSTALL_DIR').strip('"'))
)

# Dependency object for other modules
msf_public_dep = declare_dependency(
  link_with : msf_public_lib,
  include_directories : include_directories('.'),
  sources : public_headers
)

# 注册到模块依赖
module_dependencies += {'msf_public_dep': msf_public_dep}