pipeline {
    // 顶层使用agent none，让各个stage自己指定agent
    agent none
    
    environment {
        // MinIO配置（已在docker-compose中设置，这里可选）
        MINIO_ENDPOINT = "minio:9000"
        // Python模块路径
        PYTHONPATH = "/workspace/script"
    }

    /* 仅 Multibranch Pipeline 有效：第一次扫描后才会注册触发器 */
    triggers {
        GenericTrigger(
            genericVariables: [
                [key: 'ref', value: '$.ref']
            ],
            printContributedVariables: true,
            printPostContent:   true,
            regexpFilterText:   '$ref',
            regexpFilterExpression: "refs/heads/${env.BRANCH_NAME}",
            token: 'msf'
        )
    }

    stages {
        stage('Checkout') {
            agent any  // Checkout阶段在Jenkins节点上执行即可
            steps {
                echo '=========================================='
                echo '开始检出代码...'
                echo "当前构建的分支是: ${env.BRANCH_NAME}"
                echo '=========================================='
                checkout scm
            }
        }
        
        stage('Build') {
            agent {
                docker {
                    image 'oe-toolchain:1.2'
                    args '-u root ' +
                         '-v /home/lx/hotdrynoodle/docker-server/cross-deps/msf-euler:/opt/cross-deps:ro'
                }
            }
            steps {
                echo '=========================================='
                echo '开始编译C++项目（交叉编译aarch64）...'
                echo '=========================================='
                
                sh '''#!/bin/bash
                    # 检查交叉编译环境
                    echo "交叉编译器信息:"
                    aarch64-openeuler-linux-gnu-gcc --version | head -n 1 || true
                    echo "Meson版本:"
                    meson --version || true
                    echo "Ninja版本:"
                    ninja --version || true
                    # 清理旧的构建目录
                    rm -rf builddir
                    
                    # 配置Meson交叉编译构建
                    # meson setup build --cross-file ../config/docker-cross-aarch64.ini --prefix=/workspace
                    chmod +x ./build.sh
                    ./build.sh setup -c config/docker-cross-aarch64.ini -w
                    # 使用Ninja编译
                    #ninja -C build -v
                    ./build.sh compile
                    # 安装插件
                    ./build.sh install
                    # 清理旧的构建目录
                    rm -rf builddir
                '''
                echo '编译完成！'
            }
            post {
                success {
                    // stash编译产物供后续阶段使用
                    stash includes: 'MSF_PLUGINS/linux-aarch64/**/*, test/**/*', name: 'build-artifacts'
                    // 归档编译产物供下载
                    archiveArtifacts artifacts: 'MSF_PLUGINS/linux-aarch64/**/*', 
                                     fingerprint: true,
                                     allowEmptyArchive: false
                }
            }
        }
        stage('Test') {
            // 上面补充的测试阶段代码
            agent {
                docker {
                    image 'openeuler/openeuler:22.03-lts'
                    args  '-v /home/lx/hotdrynoodle/docker-server/cross-deps/msf-euler:/opt/cross-deps:ro ' + 
                          '-v /home/lx/hotdrynoodle/docker-server/deploy-aarch64/msf/data:${WORKSPACE}/data:ro '
                }
            }
            steps {
                echo '=========================================='
                echo '开始执行测试...'
                echo '=========================================='
                
                // 恢复编译产物
                unstash 'build-artifacts'
                
                sh '''#!/bin/bash
                    set -e

                    # 添加运行库路径 /opt/cross-deps/lib
                    export LD_LIBRARY_PATH="/opt/cross-deps/lib:$LD_LIBRARY_PATH"

                    # 添加PATH /opt/cross-deps/bin
                    export PATH="/opt/cross-deps/bin:$PATH"

                    # 创建软链接
                    if [ ! -f /lib64/ld-linux-aarch64.so.1 ]; then
                        ln -s /lib/ld-linux-aarch64.so.1 /lib64/ld-linux-aarch64.so.1
                        echo "创建软链接: /lib64/ld-linux-aarch64.so.1 -> /lib/ld-linux-aarch64.so.1"
                    else
                        echo "软链接已存在: /lib64/ld-linux-aarch64.so.1"
                    fi

                    # 检查编译产物是否存在
                    if [ ! -d "MSF_PLUGINS/linux-aarch64" ]; then
                        echo "错误：未找到编译产物目录"
                        exit 1
                    fi
                    
                    # 进入目标目录
                    cd tests/binsrc_filtertest

                    # 运行测试程序
                    echo "运行测试程序: ./test_binfilesrc_imagefilter.sh"
                    ./test_binfilesrc_imagefilter.sh -f ../../data/CDG-1_20250327223330_4036_A1.dat
                    
                    if [ $? -eq 0 ]; then
                        echo "✓ 测试程序 mp4_filter.sh 执行成功"
                    else
                        echo "✗ 测试程序 mp4_filter.sh 执行失败"
                        exit 1
                    fi
                    
                    echo "测试执行完成！"
                    '''
            }
            post {
                success {
                    // 测试通过后，把“最终”产物收走
                    archiveArtifacts artifacts: 'tests/binsrc_filtertest/*.webm',
                                fingerprint: true,
                                allowEmptyArchive: false
                }
            }
        }
    }
    
    post {
        success {
            echo '=========================================='
            echo '✓ 构建成功！'
            echo '=========================================='
            echo '编译产物已归档，可在构建页面下载'
        }
        failure {
            echo '=========================================='
            echo '✗ 构建失败！'
            echo '=========================================='
        }
        always {
            echo '清理工作空间...'
            // 可选：保留构建产物或清理
        }
    }
}

