# MSF 文档网站

欢迎使用 MSF（MediaStream Forge）遥感影像处理框架的技术文档！

## 快速预览

### 方法 1: 使用提供的脚本（最简单）

```bash
# 在 docs 目录下
./serve.sh

# 或指定端口
./serve.sh 8080
```

然后在浏览器中打开 http://localhost:3000

### 方法 2: 手动启动

```bash
cd docs
python3 -m http.server 3000
```

## 文档结构

```
docs/
├── index.html              # Docsify 入口文件
├── README.md               # 首页
├── _sidebar.md             # 侧边栏导航
├── _navbar.md              # 顶部导航栏
├── guide/                  # 项目指南
│   ├── introduction.md     # 项目介绍
│   ├── quick-start.md      # 快速开始
│   └── architecture.md     # 架构设计
├── build/                  # 构建指南
│   ├── environment.md      # 环境依赖
│   ├── meson-intro.md      # Meson 构建系统
│   ├── build-process.md    # 构建步骤
│   └── cross-compile.md    # 交叉编译
├── tutorial/               # 开发教程
│   ├── hello-filter.md     # Hello MSF Filter
│   ├── algorithm-processor.md  # 算法处理器开发
│   └── testing.md          # 测试脚本编写
├── development/            # 插件开发指南
│   ├── plugin-system.md    # 插件系统概述
│   ├── property-system.md  # 属性系统
│   ├── algorithm-factory.md # 算法工厂模式
│   └── gstreamer-integration.md # GStreamer 集成
├── api/                    # API 参考
│   ├── algorithm-processor.md  # IAlgorithmProcessor
│   ├── property-system.md      # 属性系统API
│   ├── metadata-system.md      # 元数据系统API
│   ├── source-elements.md      # Source 元素
│   └── filter-elements.md      # Filter 元素
├── examples/               # 示例
│   ├── yolov8-detection.md     # YOLOv8 检测
│   ├── deepsort-tracking.md    # DeepSort 追踪
│   └── pipeline-examples.md    # 管道示例
├── faq/                    # 常见问题
│   └── README.md
├── changelog/              # 更新记录
│   └── README.md
└── HOW_TO_VIEW.md          # 查看文档的详细说明
```

## 主要特性

- ✅ **Docsify** 驱动 - 轻量级、无需构建
- ✅ **PlantUML** 支持 - 自动渲染 UML 图表
- ✅ **全文搜索** - 快速查找内容
- ✅ **代码高亮** - 支持多种编程语言
- ✅ **响应式设计** - 适配各种屏幕尺寸
- ✅ **中文优化** - 针对中文阅读优化

## 核心文档推荐

### 新手入门
1. [项目介绍](/guide/introduction) - 了解 MSF 是什么
2. [快速开始](/guide/quick-start) - 5分钟搭建环境
3. [Hello MSF Filter](/tutorial/hello-filter) - 第一个插件

### 开发者
1. [架构设计](/guide/architecture) - 深入理解系统
2. [属性系统](/development/property-system) - 核心机制
3. [构建指南](/build/build-process) - 编译和安装

### 示例学习
1. [YOLOv8 检测](/examples/yolov8-detection) - 目标检测
2. [DeepSort 追踪](/examples/deepsort-tracking) - 多目标追踪
3. [管道示例](/examples/pipeline-examples) - 管道配置

## 贡献文档

欢迎贡献文档！步骤：

1. 在相应目录创建或编辑 `.md` 文件
2. 使用 Markdown 语法编写
3. 更新 `_sidebar.md` 添加导航链接
4. 本地预览确认
5. 提交 Pull Request

### 文档编写规范

- 使用清晰的标题层次
- 代码块指定语言（\`\`\`cpp, \`\`\`bash）
- 使用 PlantUML 绘制图表
- 添加实际可运行的示例
- 保持简洁明了

## 部署

### GitHub Pages

```bash
# 推送到 gh-pages 分支
git subtree push --prefix docs origin gh-pages
```

### 静态服务器

将 `docs/` 目录部署到任何静态文件服务器（Nginx、Apache 等）。

详见 [HOW_TO_VIEW.md](HOW_TO_VIEW.md)。

## 相关资源

- [MSF 项目仓库](../)
- [Docsify 文档](https://docsify.js.org/)
- [PlantUML 文档](https://plantuml.com/)
- [GStreamer 官方文档](https://gstreamer.freedesktop.org/documentation/)

## 反馈

如有文档问题或建议，请：
- 提交 Issue
- 发起 Pull Request
- 联系项目维护者

---

**开始探索 MSF 文档，构建你的遥感影像处理管道！** 🚀

