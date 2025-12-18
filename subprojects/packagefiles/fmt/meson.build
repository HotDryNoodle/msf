# fmt meson.build - 从源码构建 fmt 动态库
# 适用于 fmt 11.x

project('fmt', 'cpp',
    version: '11.2.0',
    license: 'MIT',
    default_options: [
        'cpp_std=c++17',
        'default_library=shared',
        'warning_level=1'
    ]
)

# fmt 源文件
fmt_sources = files(
    'src/format.cc',
    'src/os.cc',
)

# 包含目录
fmt_inc = include_directories('include')

# 编译参数 - 跨平台符号导出
fmt_compile_args = []

# 平台特定链接参数
fmt_link_args = []
if host_machine.system() == 'windows'
    # Windows: 导出符号
    fmt_compile_args += ['-DFMT_EXPORT']
elif host_machine.system() == 'darwin'
    # macOS: 设置 install_name 为 @rpath/ 格式
    fmt_link_args += ['-Wl,-install_name,@rpath/libfmt.dylib']
else
    # Linux: 设置 soname
    fmt_link_args += ['-Wl,-soname,libfmt.so']
endif

# 构建库
fmt_lib = library('fmt',
    fmt_sources,
    include_directories: fmt_inc,
    cpp_args: fmt_compile_args,
    link_args: fmt_link_args,
    install: true,
    install_dir: join_paths(meson.global_source_root(), 'MSF_PLUGINS/' + host_machine.system() + '-' + host_machine.cpu_family()),
    install_rpath : host_machine.system() == 'darwin' ? '@loader_path' : '$ORIGIN',
    gnu_symbol_visibility: 'default',
)

# 声明依赖
fmt_dep = declare_dependency(
    link_with: fmt_lib,
    include_directories: fmt_inc,
    compile_args: host_machine.system() == 'windows' ? ['-DFMT_SHARED'] : [],
)

# 导出变量
meson.override_dependency('fmt', fmt_dep)
