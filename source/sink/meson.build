# MSF Sink Elements Build Configuration

# Sink plugin sources
sink_sources = [
  'meta_checker_sink.cpp',
  'class_file_sink.cpp',
  'detect_crop_sink.cpp',
  'plugin_init.cpp'
]

# Build sink plugin as shared library
msf_sink_plugin = library('gstmsfsinks',
  sink_sources,
  c_args : ['-DPACKAGE="MSF"', '-DVERSION="1.0"'],
  cpp_args : ['-DPACKAGE="MSF"', '-DVERSION="1.0"'],
  include_directories : include_directories('.', '../public'),
  dependencies : [
    msf_dependencies['gst_dep'],
    msf_dependencies['gst_base_dep'],
    msf_dependencies['gst_video_dep'],
    module_dependencies['msf_public_dep'],  # includes spdlog dependency
    msf_dependencies['opencv_dep']
  ],
  install : true,
  install_dir : join_paths(meson.project_source_root(), 
                           project_config.get('PLUGINS_INSTALL_DIR').strip('"')),
  install_rpath : host_machine.system() == 'darwin' ? '@loader_path' : '$ORIGIN'
)

message('MSF Sink elements configured successfully')
