project('lynxi_detector', 'cpp', meson_version:'>= 1.6.0',
    version: '1.0.0',
    default_options: [
    'c_std=c99',
    'cpp_std=c++17',
    'default_library=shared',  # 同时生成静态库和动态库
    'warning_level=1',
    'buildtype=release',
    ]
)

# ===== 平台和架构验证 =====
if not meson.is_cross_build()
    error('Lynxi依赖仅支持交叉编译环境')
endif

target_system = host_machine.system()
target_arch = host_machine.cpu_family()

if target_system != 'linux' or target_arch != 'aarch64'
    error('Lynxi依赖仅支持Linux-AArch64平台')
endif

# ===== 库路径配置 =====
lynxi_root = get_option('lynxi_root')

sdk_deps_dir = lynxi_root / 'lib/lynxi'
sdk_inc_dir = lynxi_root / 'include/lynxi'

# ===== SDK依赖库查找 =====
cpp = meson.get_compiler('cpp')

required_libraries = [
    'LYNCHIPSDKCLIENT',
    'LYNCHIPSDKCLIENTCOMM', 
    'LYNSMICLIENTCOMM'
]

lynxi_deps = []
foreach lib_name : required_libraries
    lib_dep = cpp.find_library(lib_name, 
                               required: false, 
                               dirs: [sdk_deps_dir])
    if not lib_dep.found()
        error('Lynxi库 @0@ 未在 @1@ 中找到'.format(lib_name, sdk_deps_dir))
    endif
    lynxi_deps += [lib_dep]
endforeach

# SDK相关功能封装
# 1. 包含目录配置
cur_include_dir = ['src/include', 'src/infer']

include_dirs = [sdk_inc_dir] + cur_include_dir

# 2. 源码文件列表
sources = files(
    'src/infer/environment.cpp',
    'src/infer/smi.cpp',
    'src/infer/typeConv.cpp',
    'src/infer/yolovXPostProcess.cpp'
)

# 3. 动态库
shared_library = shared_library(
  meson.project_name(),
  sources: sources,
  version: meson.project_version(),
  soversion: meson.project_version().split('.')[0],  # ABI 版本
  include_directories: include_directories(include_dirs),
  dependencies: [lynxi_deps],  # 外部依赖
  install: true,
  install_dir: join_paths(meson.project_source_root(),
                        '../../' + get_option('lyndeps_install_path')),
  name_prefix: '',  # 某些平台前缀处理
)

# ===== 统一依赖对象 =====
lynxi_dep = declare_dependency(
    include_directories: include_directories(include_dirs),
    dependencies: [lynxi_deps],
    link_with: shared_library,  # 默认链接动态库
)

# ===== 配置验证 =====
lynxi_summary = {
    'SDK Path': lynxi_root,
    'Library Dir': sdk_deps_dir,
    'Include Dir': include_dirs,
    'Libraries': required_libraries.length(),
    'Target': '@0@-@1@'.format(target_system, target_arch)
}

summary(lynxi_summary, section: 'Lynxi Dependencies')
