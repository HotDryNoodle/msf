public_sources = [
  'msf_meta_base.c',
  'property_system.cpp',
  'unit.cpp'
]

public_headers = [
  'msf_meta_base.h',
  'property_system.hpp',
  'unit.hpp'
]

# Build as static library for internal use
msf_public_lib = static_library('msfpublic',
  public_sources,
  c_args : ['-DPACKAGE="MSF"', '-DVERSION="1.0"'],
  cpp_args : ['-std=c++17', '-DPACKAGE="MSF"', '-DVERSION="1.0"'],
  include_directories : include_directories('.'),
  dependencies : [
        msf_dependencies['gst_dep'], 
        msf_dependencies['gst_base_dep'], 
        msf_dependencies['gst_video_dep'],
        msf_dependencies['opencv_dep']
    ],
  install : false
)

# Dependency object for other modules
msf_public_dep = declare_dependency(
  link_with : msf_public_lib,
  include_directories : include_directories('.'),
  sources : public_headers
)

# 注册到模块依赖
module_dependencies += {'msf_public_dep': msf_public_dep}