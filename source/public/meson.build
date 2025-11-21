public_sources = [
#   'msf_meta_base.c',
  'property_system.cpp',
  'unit.cpp',
  'rs_image_meta_impl.cpp',
  'tracking_meta_impl.cpp',
  'image_dir_meta.cpp',
  'classification_meta.cpp'
]

public_headers = [
#   'msf_meta_base.h',
  'property_system.hpp',
  'unit.hpp',
  'msf_meta.hpp',
  'meta_factory.hpp',
  'rs_image_meta_impl.hpp',
  'tracking_meta_impl.hpp',
  'image_dir_meta.hpp',
  'classification_meta.hpp'
]

# Build as shared library (动态库) - 确保全局对象构造函数自动执行，完成 meta 类型注册
msf_public_lib = shared_library('msfpublic',
  public_sources,
  c_args : ['-DPACKAGE="MSF"', '-DVERSION="1.0"'],
  cpp_args : ['-DPACKAGE="MSF"', '-DVERSION="1.0"'],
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