# spdlog meson.build - 从源码构建 spdlog 动态库
# 适用于 spdlog 1.15.x

project('spdlog', 'cpp',
    version: '1.15.2',
    license: 'MIT',
    default_options: [
        'cpp_std=c++17',
        'default_library=shared',
        'warning_level=1'
    ]
)

# 获取选项
compile_library = get_option('compile_library')
external_fmt = get_option('external_fmt')
default_lib = get_option('default_library')
is_shared_lib = compile_library and default_lib == 'shared'

# 编译器
cpp = meson.get_compiler('cpp')

# spdlog 源文件（编译为库时需要）
spdlog_sources = files(
    'src/spdlog.cpp',
    'src/stdout_sinks.cpp',
    'src/color_sinks.cpp',
    'src/file_sinks.cpp',
    'src/async.cpp',
    'src/cfg.cpp',
)

# 包含目录
spdlog_inc = include_directories('include')

# 编译参数 - 始终定义 SPDLOG_SHARED_LIB 以导出符号
spdlog_compile_args = [
    '-DSPDLOG_COMPILED_LIB',
    '-DSPDLOG_SHARED_LIB',           # 必须定义以导出符号
    '-fvisibility=default'            # 强制使用默认可见性
]

# 平台特定链接参数
spdlog_link_args = []
if is_shared_lib
    if host_machine.system() == 'darwin'
        # 设置 install_name 为 @rpath/ 格式，实现可移植性
        spdlog_link_args += ['-Wl,-install_name,@rpath/libspdlog.dylib']
    elif host_machine.system() != 'windows'
        # Linux: 设置 soname
        spdlog_link_args += ['-Wl,-soname,libspdlog.so']
    endif
endif

# 依赖列表

thread_dep = dependency('threads')   # 跨平台，Linux 会自动展开为 -pthread
spdlog_deps = [thread_dep]
spdlog_user_args = []

# 外部 fmt 依赖
if external_fmt.enabled()
    # 强制从子项目获取 fmt，避免使用系统版本
    fmt_subproj = subproject('fmt', required: true)
    fmt_dep = fmt_subproj.get_variable('fmt_dep')
    spdlog_deps += fmt_dep
    spdlog_compile_args += ['-DSPDLOG_FMT_EXTERNAL']
    spdlog_user_args += ['-DSPDLOG_FMT_EXTERNAL']
endif

# 构建库
if compile_library
    # 动态/静态编译库时，传递编译宏
    lib_user_args = ['-DSPDLOG_COMPILED_LIB', '-DSPDLOG_SHARED_LIB'] + spdlog_user_args
    
    rpath_map = {
        'darwin': '@loader_path',
        'linux': '$ORIGIN',
        'windows': ''
    }
    install_rpath = rpath_map.get(host_machine.system(), '')

    spdlog_lib = library('spdlog',
        spdlog_sources,
        include_directories: spdlog_inc,
        dependencies: spdlog_deps,
        cpp_args: spdlog_compile_args,
        link_args: spdlog_link_args,
        install: true,
        install_dir: join_paths(meson.global_source_root(), 'MSF_PLUGINS/' + host_machine.system() + '-' + host_machine.cpu_family()),
        install_rpath : install_rpath,
        # 不使用 gnu_symbol_visibility，而是通过 cpp_args 控制
    )
    
    spdlog_dep = declare_dependency(
        link_with: spdlog_lib,
        include_directories: spdlog_inc,
        dependencies: spdlog_deps,
        compile_args: lib_user_args,
    )
else
    # Header-only 模式
    spdlog_dep = declare_dependency(
        include_directories: spdlog_inc,
        dependencies: spdlog_deps,
        compile_args: spdlog_user_args,
    )
endif

# 导出变量
meson.override_dependency('spdlog', spdlog_dep)
