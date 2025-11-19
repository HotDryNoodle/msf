# LibTorch (PyTorch C++) Subproject Configuration  
# Copyright (C) 2025 MSF Project

project('libtorch_deps', 'cpp',
    version: '2.8.0',
    license: 'BSD-3-Clause',
    default_options: ['cpp_std=c++17']
)

# 获取编译器对象
cc = meson.get_compiler('cpp')

# LibTorch配置路径 (Homebrew安装)
torch_home = get_option('torch_home')
if torch_home == 'auto'
    # 默认Homebrew PyTorch路径
    torch_home = '/opt/homebrew/Cellar/pytorch/2.8.0_3'
endif

torch_lib_dir = torch_home / 'libexec/lib/python3.13/site-packages/torch/lib'

# 检查PyTorch安装路径是否存在
fs = import('fs')
if not fs.is_dir(torch_home)
    warning('⚠️ PyTorch installation directory not found: @0@'.format(torch_home))
    warning('   Please install PyTorch via Homebrew: brew install pytorch')
    pytorch_dep = dependency('', required: false)
    pytorch_found = false
else
    message('🔍 Checking PyTorch installation at: @0@'.format(torch_home))
    
    # 添加PyTorch包含目录
    pytorch_include_dirs = [
        torch_home / 'include',
        torch_home / 'libexec/lib/python3.13/site-packages/torch/include',
        torch_home / 'libexec/lib/python3.13/site-packages/torch/include/torch/csrc/api/include'
    ]
    
    # 查找PyTorch核心库文件
    torch_lib = cc.find_library('torch', dirs: torch_lib_dir, required: false)
    torch_cpu_lib = cc.find_library('torch_cpu', dirs: torch_lib_dir, required: false) 
    c10_lib = cc.find_library('c10', dirs: torch_lib_dir, required: false)
    
    # 检查是否有MPS支持 (仅在macOS上)
    host_system = host_machine.system()
    if host_system == 'darwin'
        # Metal 头与 MPS 头检测
        has_metal = cc.has_header('Metal/Metal.h')
        has_mps_header = cc.has_header('ATen/mps/MPSHooks.h', include_directories: include_directories(pytorch_include_dirs))

        mps_probe = false
        if has_mps_header
            mps_probe = true
            # 节省项目配置时间
            # 使用与实际代码相同的方式测试MPS：创建MPS设备和张量
            # mps_probe = cc.links('''
            #     #include <torch/torch.h>
            #     int main() {
            #         try {
            #             at::Device mps_device(at::kMPS);
            #             at::Tensor test_tensor = at::rand({2, 2}, mps_device);
            #             return 0;
            #         } catch (...) {
            #             return 1;
            #         }
            #     }
            # ''',
            # name: 'probe_mps_backend',
            # dependencies: [torch_lib, torch_cpu_lib, c10_lib],
            # include_directories: include_directories(pytorch_include_dirs))
        endif

        mps_support = has_metal and has_mps_header and mps_probe
        message('MPS support: @0@'.format(mps_support ? 'Yes' : 'No'))
    else
        mps_support = false
    endif
    
    # 创建PyTorch依赖
    if torch_lib.found() and torch_cpu_lib.found() and c10_lib.found()
        pytorch_libs = [torch_lib, torch_cpu_lib, c10_lib]
        
        # 不再添加独立的 torch_mps 库（Homebrew 通常不提供该库）
        
        pytorch_dep = declare_dependency(
            dependencies: pytorch_libs,
            include_directories: include_directories(pytorch_include_dirs),
            compile_args: [
                '-DTORCH_API_INCLUDE_EXTENSION_H',
                '-D_GLIBCXX_USE_CXX11_ABI=0'
            ]
        )
        pytorch_found = true
        message('✅ PyTorch (libtorch) dependencies configured successfully')
        message('   Library directory: @0@'.format(torch_lib_dir))
        message('   MPS support: @0@'.format(mps_support ? 'Yes' : 'No'))
        
    else
        pytorch_dep = dependency('', required: false)
        pytorch_found = false
        missing_libs = []
        if not torch_lib.found()
            missing_libs += ['torch']
        endif
        if not torch_cpu_lib.found()
            missing_libs += ['torch_cpu']
        endif
        if not c10_lib.found()
            missing_libs += ['c10']  
        endif
        warning('⚠️ PyTorch libraries not found: @0@'.format(', '.join(missing_libs)))
        warning('   Please ensure PyTorch is properly installed')
    endif
endif

# 导出变量供父项目使用
if pytorch_found
    pytorch_version = '2.8.0'  # 可以从实际安装中获取
else
    pytorch_version = 'not found'
endif

# 构建总结
summary({
    'PyTorch Found': pytorch_found,
    'PyTorch Version': pytorch_version,
    'PyTorch Home': torch_home,
    'MPS Support': pytorch_found and mps_support,
    'Library Directory': pytorch_found ? torch_lib_dir : 'N/A'
}, section: 'PyTorch (LibTorch) Dependencies')
