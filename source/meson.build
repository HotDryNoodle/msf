# MSF Source Directory Build Configuration

# ===== 源码构建根配置 =====

# 包含全局配置
config_inc = include_directories('..')

# 公共编译选项
common_c_args = [
    '-DPACKAGE="@0@"'.format(meson.project_name()),
    '-DVERSION="@0@"'.format(meson.project_version()),
    '-DHAVE_CONFIG_H'
]

common_cpp_args = common_c_args + [
    '-Wall', 
    '-Wextra'
]

# ===== 模块构建策略 =====
build_order = []
module_dependencies = {}

# Meta模块（基础依赖）
if get_option('enable_all_plugins') or get_option('enable_src') or get_option('enable_filter')
    build_order += ['public']
endif

# 数据源模块
if get_option('enable_all_plugins') and get_option('enable_src')
    build_order += ['src'] 
endif

# 滤波器模块 
if get_option('enable_all_plugins') and get_option('enable_filter')
    build_order += ['filter']
endif

# 输出模块
if get_option('enable_all_plugins') and get_option('enable_sink')
    build_order += ['sink']
endif

# ===== 按序构建模块 =====
foreach module : build_order
    message('构建模块: @0@'.format(module))
    subdir(module)
endforeach

# ===== 构建总结 =====
module_summary = {}
foreach module : build_order
    module_summary += {module : true}
endforeach

summary(module_summary, section: 'MSF模块构建状态')
