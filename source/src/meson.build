# MSF Binary File Source Plugin Build Configuration

plugin_name = 'msfsrc'

src_sources = [
  'rs_raw_src.c',
  'bin_file_src.c',
  'format_factory.cpp',
  'format_factory_c_api.cpp', 
  'cdg00_reader.cpp',
  'img_scan_src.cpp',
  'plugin_init.cpp'
]

src_headers = [
  'rs_raw_src.h',
  'bin_file_src.h',
  'format_factory.hpp',
  'format_reader.hpp',
  'cdg00_reader.hpp',
  'img_scan_src.hpp'
]

# ===== 编译选项配置 =====
src_c_args = common_c_args + [
    '-DPACKAGE="MSF"',
    '-DPLUGIN_NAME=@0@'.format(plugin_name),
    '-DVERSION=@0@'.format(project_config.get('MSF_VERSION_STRING')),
    '-DPROJECT_NAME="MSF-PROJECT"',
]

src_cpp_args = common_cpp_args + [
    '-DPACKAGE="MSF"',
    '-DPLUGIN_NAME=@0@'.format(plugin_name),
    '-DVERSION=@0@'.format(project_config.get('MSF_VERSION_STRING')),
    '-DPROJECT_NAME="MSF-PROJECT"',
]

# ===== 依赖关系 =====
src_deps = [
    msf_dependencies['gst_dep'],
    msf_dependencies['gst_base_dep'],
    msf_dependencies['gst_video_dep'],
    module_dependencies.get('msf_public_dep', dependency('', required: false)),
    msf_dependencies['opencv_dep']
]

# ===== 构建目标 ===== (mixed C/C++)
msf_src_lib = library('gst' + plugin_name,
  src_sources,
  c_args : src_c_args,
  cpp_args : src_cpp_args,
  include_directories : [
    config_inc,
    include_directories('.'),
    include_directories('../public')
  ],
  dependencies : src_deps,
  install : true,
  install_dir : join_paths(meson.project_source_root(), 
                           project_config.get('PLUGINS_INSTALL_DIR').strip('"'))
)

# ===== 依赖导出 =====
msf_src_dep = declare_dependency(
  link_with : msf_src_lib,
  include_directories : include_directories('.'),
  dependencies: src_deps
)

# 注册到模块依赖
module_dependencies += {'msf_src_dep': msf_src_dep}
