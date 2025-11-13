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
                    image 'msf-cross-aarch64:1.0'
                    args '-u root ' +
                         '-v /home/lx/hotdrynoodle/docker-server/cross-deps/msf:/opt/cross-deps:ro'
                }
            }
            steps {
                echo '=========================================='
                echo '开始编译C++项目（交叉编译aarch64）...'
                echo '=========================================='
                
                sh '''#!/bin/bash
                    # 检查交叉编译环境
                    echo "交叉编译器信息:"
                    aarch64-linux-gnu-gcc --version | head -n 1 || true
                    echo "Meson版本:"
                    meson --version || true
                    echo "Ninja版本:"
                    ninja --version || true
                    # 手动执行
                    /usr/local/bin/docker-entrypoint.sh   # 手动执行
                    # 清理旧的构建目录
                    #rm -rf builddir
                    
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
                    // 归档编译产物供下载
                    archiveArtifacts artifacts: 'MSF_PLUGINS/linux-aarch64/**/*', 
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

