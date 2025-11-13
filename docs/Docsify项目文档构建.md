# Docsify 项目文档构建

> 本文档详细介绍 Docsify 文档生成工具的使用方法、工作原理以及本地化部署方案。

## 目录

- [什么是 Docsify](#什么是-docsify)
- [为什么选择 Docsify](#为什么选择-docsify)
- [快速开始](#快速开始)
- [工作原理详解](#工作原理详解)
- [构建流程](#构建流程)
- [目录结构](#目录结构)
- [配置详解](#配置详解)
- [插件系统](#插件系统)
- [PlantUML 集成](#plantuml-集成)
- [本地化部署](#本地化部署)
- [最佳实践](#最佳实践)
- [常见问题](#常见问题)

---

## 什么是 Docsify

**Docsify** 是一个神奇的文档网站生成器，它可以将 Markdown 文件实时渲染成美观的文档网站。

### 核心特点

- ✅ **无需构建**：不像 VuePress、GitBook 需要预编译，Docsify 是运行时渲染
- ✅ **轻量级**：只需一个 HTML 文件即可启动
- ✅ **纯静态**：所有文件都是静态的，易于部署
- ✅ **实时渲染**：在浏览器中实时解析 Markdown
- ✅ **插件丰富**：支持搜索、代码高亮、图表渲染等
- ✅ **主题美观**：提供多种现代化主题
- ✅ **SEO 友好**：支持服务端渲染

### 技术架构

```
Docsify = 单页应用 (SPA) + Markdown 解析器 + 路由系统
```

---

## 为什么选择 Docsify

### 与其他工具对比

| 工具 | 构建方式 | 部署复杂度 | 学习成本 | 适用场景 |
|------|----------|-----------|---------|---------|
| **Docsify** | 运行时渲染 | 低 | 低 | 中小型项目文档 |
| VuePress | 预编译构建 | 中 | 中 | 需要 SEO 的项目 |
| GitBook | 预编译构建 | 中 | 中 | 电子书、教程 |
| Docusaurus | React 构建 | 高 | 高 | 大型开源项目 |
| MkDocs | Python 构建 | 中 | 中 | Python 项目 |

### 优势

1. **零配置启动**：创建一个 `index.html` 和 `README.md` 即可
2. **极低维护成本**：修改 Markdown 后刷新即可看到效果
3. **部署简单**：任何静态文件服务器都可以托管
4. **开发体验好**：支持热重载、实时预览
5. **扩展性强**：丰富的插件生态

### 劣势

1. **SEO 较弱**：默认是客户端渲染（可通过 SSR 改善）
2. **首次加载慢**：需要加载 JS 框架
3. **需要 HTTP 服务器**：不能直接用 `file://` 协议打开
4. **搜索功能**：全文搜索是客户端实现，大文档可能慢

---

## 快速开始

### 方法 1：手动创建（最简单）

1. **创建项目目录**

```bash
mkdir my-docs
cd my-docs
```

2. **创建 `index.html`**

```html
<!DOCTYPE html>
<html>
<head>
  <meta charset="UTF-8">
  <title>我的文档</title>
  <link rel="stylesheet" href="//cdn.jsdelivr.net/npm/docsify@4/lib/themes/vue.css">
</head>
<body>
  <div id="app"></div>
  <script>
    window.$docsify = {
      name: '我的文档',
      loadSidebar: true,
    }
  </script>
  <script src="//cdn.jsdelivr.net/npm/docsify@4"></script>
</body>
</html>
```

3. **创建 `README.md`**

```markdown
# 欢迎

这是我的项目文档首页。

## 特性

- 简单易用
- 功能强大
```

4. **启动本地服务器**

```bash
# 使用 Python
python3 -m http.server 3000

# 或使用 Docsify CLI
npx docsify serve .
```

5. **访问**：打开浏览器访问 `http://localhost:3000`

### 方法 2：使用 Docsify CLI

```bash
# 安装 CLI
npm install -g docsify-cli

# 初始化项目
docsify init ./docs

# 启动预览
docsify serve docs
```

---

## 工作原理详解

### 整体架构

```
┌─────────────────────────────────────────────────────┐
│                   用户浏览器                         │
├─────────────────────────────────────────────────────┤
│                                                      │
│  1. 加载 index.html                                 │
│  2. 执行 Docsify JS                                 │
│  3. 根据 URL 路由请求对应 .md 文件                   │
│  4. 在浏览器中解析 Markdown → HTML                   │
│  5. 应用主题样式和插件功能                            │
│  6. 渲染最终页面                                     │
│                                                      │
└─────────────────────────────────────────────────────┘
         ↓ AJAX 请求               ↑ 返回 MD 文件
┌─────────────────────────────────────────────────────┐
│              静态文件服务器 (HTTP Server)             │
├─────────────────────────────────────────────────────┤
│                                                      │
│  - index.html                                       │
│  - README.md                                        │
│  - _sidebar.md                                      │
│  - guide/introduction.md                            │
│  - ...                                              │
│                                                      │
└─────────────────────────────────────────────────────┘
```

### 加载流程

```
用户访问 http://localhost:3000
            ↓
[1] 浏览器请求 index.html
            ↓
[2] 服务器返回 index.html
            ↓
[3] 浏览器解析 HTML，发现需要加载外部资源
            ↓
[4] 浏览器向 CDN 发起多个并行请求
    ├─ cdn.jsdelivr.net (请求 CSS 主题)
    ├─ cdn.jsdelivr.net (请求 Docsify 核心 JS)
    ├─ cdn.jsdelivr.net (请求搜索插件)
    ├─ cdn.jsdelivr.net (请求代码高亮插件)
    └─ unpkg.com (请求 PlantUML 插件)
            ↓
[5] CDN 服务器返回这些文件到浏览器
            ↓
[6] 浏览器下载并缓存所有资源（约 100-200KB）
            ↓
[7] 浏览器执行 Docsify.js
            ↓
[8] Docsify 初始化，读取配置（window.$docsify）
            ↓
[9] 根据配置加载 _sidebar.md 和 _navbar.md
            ↓
[10] 根据 URL 路由（如 #/guide/intro）请求对应的 .md 文件
            ↓
[11] 服务器返回 Markdown 文件
            ↓
[12] Docsify 在浏览器中实时将 Markdown 渲染为 HTML
            ↓
[13] 应用主题样式和插件功能
            ↓
[14] 用户看到最终的文档页面
```

### 关键概念

#### 1. **客户端渲染 (CSR)**

所有处理都在**用户浏览器**中完成：
- 服务器只负责提供静态文件
- Markdown → HTML 转换在浏览器执行
- 路由跳转不刷新页面（SPA）

#### 2. **资源下载位置**

```
你的服务器提供：
  ✓ index.html
  ✓ *.md 文档文件
  ✓ _sidebar.md / _navbar.md
  ✓ 图片等静态资源

CDN 服务器提供：
  ✓ Docsify 核心库 (JS)
  ✓ CSS 主题文件
  ✓ 插件 JS 文件

所有资源最终下载到：
  ✓ 用户的浏览器（客户端）
  ✓ 浏览器缓存
```

#### 3. **路由机制**

Docsify 使用 Hash 路由：

```
URL: http://localhost:3000/#/guide/introduction
                                ↓
Docsify 解析路由: /guide/introduction
                                ↓
请求文件: guide/introduction.md
                                ↓
渲染到页面
```

---

## 构建流程

### 传统文档工具 vs Docsify

#### 传统工具（如 VuePress）

```
编写 Markdown
    ↓
运行构建命令: npm run build
    ↓
构建工具处理：
  - 解析 Markdown
  - 生成 HTML
  - 打包 JS/CSS
  - 优化资源
    ↓
生成 dist/ 目录（预生成的 HTML）
    ↓
部署到服务器
    ↓
用户访问，直接加载 HTML
```

#### Docsify 方式

```
编写 Markdown
    ↓
创建 index.html（仅一次）
    ↓
直接部署源文件
    ↓
用户访问
    ↓
浏览器实时渲染 Markdown
```

**优势**：无需构建步骤，修改即生效  
**劣势**：首次加载需要下载 JS 并解析

---

## 目录结构

### 标准目录结构

```
docs/
├── index.html              # 唯一的 HTML 文件（入口）
├── README.md               # 首页内容
├── _sidebar.md             # 侧边栏导航（可选）
├── _navbar.md              # 顶部导航栏（可选）
├── .nojekyll              # 防止 GitHub Pages 使用 Jekyll
├── guide/                  # 指南目录
│   ├── introduction.md
│   ├── quick-start.md
│   └── architecture.md
├── api/                    # API 文档
│   ├── core.md
│   └── plugins.md
├── tutorial/               # 教程
│   └── hello-world.md
└── images/                 # 图片资源
    └── logo.png
```

### 特殊文件说明

#### `index.html`
- 项目唯一的 HTML 文件
- 包含 Docsify 配置和资源引用
- 所有页面都通过这个文件渲染

#### `README.md`
- 文档首页内容
- 访问根路径时显示

#### `_sidebar.md`
- 侧边栏导航配置
- 需要在配置中启用：`loadSidebar: true`

```markdown
<!-- _sidebar.md -->
- 指南
  - [介绍](/guide/introduction)
  - [快速开始](/guide/quick-start)
  
- API
  - [核心 API](/api/core)
  - [插件 API](/api/plugins)
```

#### `_navbar.md`
- 顶部导航栏配置
- 需要在配置中启用：`loadNavbar: true`

```markdown
<!-- _navbar.md -->
- [首页](/)
- [指南](/guide/)
- [API](/api/)
- [GitHub](https://github.com/yourname/repo)
```

#### `.nojekyll`
- 空文件
- 告诉 GitHub Pages 不要用 Jekyll 处理
- 避免下划线开头的文件被忽略

---

## 配置详解

### 基本配置

在 `index.html` 中配置：

```javascript
window.$docsify = {
  // 网站名称
  name: 'MSF 框架',
  
  // GitHub 仓库地址（显示右上角）
  repo: 'https://github.com/yourname/repo',
  
  // 加载侧边栏
  loadSidebar: true,
  
  // 加载导航栏
  loadNavbar: true,
  
  // 侧边栏层级
  subMaxLevel: 3,
  
  // 切换页面后自动滚动到顶部
  auto2top: true,
  
  // 首页文件（默认 README.md）
  homepage: 'README.md',
  
  // 404 页面
  notFoundPage: true,
}
```

### 搜索配置

```javascript
search: {
  maxAge: 86400000,           // 缓存时间（毫秒）
  paths: 'auto',              // 自动搜索所有页面
  placeholder: '搜索文档',
  noData: '没有找到结果',
  depth: 6,                   // 搜索标题深度
  hideOtherSidebarContent: false,
}
```

### 代码复制配置

```javascript
copyCode: {
  buttonText: '复制',
  errorText: '错误',
  successText: '已复制'
}
```

### 分页配置

```javascript
pagination: {
  previousText: '上一页',
  nextText: '下一页',
  crossChapter: true,
  crossChapterText: true,
}
```

### 自定义样式

```html
<style>
  :root {
    /* 主题色 */
    --theme-color: #2c3e50;
    --theme-color-dark: #1a252f;
  }
  
  /* 自定义侧边栏样式 */
  .sidebar {
    background-color: #f8f9fa;
  }
  
  /* 自定义代码块样式 */
  .markdown-section pre > code {
    background: #282a36;
    color: #f8f8f2;
  }
</style>
```

---

## 插件系统

### 常用插件

#### 1. 全文搜索

```html
<script src="//cdn.jsdelivr.net/npm/docsify@4/lib/plugins/search.min.js"></script>
```

#### 2. 代码高亮（Prism.js）

```html
<!-- 语言支持 -->
<script src="//cdn.jsdelivr.net/npm/prismjs@1/components/prism-bash.min.js"></script>
<script src="//cdn.jsdelivr.net/npm/prismjs@1/components/prism-cpp.min.js"></script>
<script src="//cdn.jsdelivr.net/npm/prismjs@1/components/prism-python.min.js"></script>
```

#### 3. 代码复制按钮

```html
<script src="//cdn.jsdelivr.net/npm/docsify-copy-code@2"></script>
```

#### 4. 图片缩放

```html
<script src="//cdn.jsdelivr.net/npm/docsify@4/lib/plugins/zoom-image.min.js"></script>
```

#### 5. 分页导航

```html
<script src="//cdn.jsdelivr.net/npm/docsify-pagination@2"></script>
```

#### 6. Emoji 支持

```html
<script src="//cdn.jsdelivr.net/npm/docsify@4/lib/plugins/emoji.min.js"></script>
```

### 自定义插件

```javascript
// 在 index.html 中添加
window.$docsify = {
  plugins: [
    function(hook, vm) {
      // 初始化时调用
      hook.init(function() {
        console.log('Docsify 初始化');
      });
      
      // 每次路由切换前调用
      hook.beforeEach(function(content) {
        // 可以修改 Markdown 内容
        return content + '\n\n---\n最后更新: ' + new Date();
      });
      
      // 每次路由切换后调用
      hook.afterEach(function(html, next) {
        // 可以修改渲染后的 HTML
        next(html);
      });
      
      // 每次解析完成调用
      hook.doneEach(function() {
        console.log('页面渲染完成');
      });
    }
  ]
}
```

---

## PlantUML 集成

### 什么是 PlantUML

PlantUML 是一个开源工具，可以用简单的文本描述生成 UML 图表。

### 在 Docsify 中使用

#### 1. 引入插件

```html
<script src="//unpkg.com/docsify-plantuml/dist/docsify-plantuml.min.js"></script>
```

#### 2. 配置

```javascript
window.$docsify = {
  plantuml: {
    skin: 'default',
    // 可选：使用自定义 PlantUML 服务器
    // serverPath: 'http://localhost:8080/plantuml'
  }
}
```

#### 3. 在 Markdown 中使用

````markdown
```plantuml
@startuml
Alice -> Bob: Hello
Bob --> Alice: Hi!
@enduml
```
````

### 工作流程

```
用户编写 PlantUML 代码在 Markdown 中
            ↓
Docsify 加载 .md 文件到浏览器
            ↓
docsify-plantuml 插件识别代码块
            ↓
将 PlantUML 代码编码压缩
            ↓
构建图像 URL:
http://www.plantuml.com/plantuml/svg/[编码后的代码]
            ↓
浏览器请求该 URL
            ↓
PlantUML 服务器生成 SVG/PNG 图像
            ↓
图像返回到浏览器
            ↓
浏览器显示图像
```

### 本地 PlantUML 服务器

使用 Docker 运行本地服务器（离线使用）：

```bash
# 启动服务
docker run -d \
  --name plantuml-server \
  -p 8080:8080 \
  plantuml/plantuml-server:latest

# 验证
curl http://localhost:8080/plantuml/
```

然后配置使用本地服务器：

```javascript
window.$docsify = {
  plantuml: {
    serverPath: 'http://localhost:8080/plantuml'
  }
}
```

---

## 本地化部署

### 为什么需要本地化

1. **内网环境**：无法访问外部 CDN
2. **安全要求**：不允许依赖外部服务
3. **性能优化**：减少外部请求
4. **离线使用**：完全不需要网络

### 完整本地化方案

#### 第一步：下载所有依赖

创建 `download_assets.sh`：

```bash
#!/bin/bash
# 下载 Docsify 文档所有外部依赖到本地

set -e

ASSETS_DIR="assets"
cd "$(dirname "$0")"

echo "创建资源目录..."
mkdir -p "$ASSETS_DIR"/{docsify/{themes,plugins},prism/{themes,components},plugins}

echo "下载 Docsify 核心和主题..."
# Docsify 核心
curl -o "$ASSETS_DIR/docsify/docsify.min.js" \
  "https://cdn.jsdelivr.net/npm/docsify@4/lib/docsify.min.js"

# Docsify 主题
curl -o "$ASSETS_DIR/docsify/themes/vue.css" \
  "https://cdn.jsdelivr.net/npm/docsify@4/lib/themes/vue.css"

echo "下载 Docsify 插件..."
# 搜索插件
curl -o "$ASSETS_DIR/docsify/plugins/search.min.js" \
  "https://cdn.jsdelivr.net/npm/docsify@4/lib/plugins/search.min.js"

# 图片缩放插件
curl -o "$ASSETS_DIR/docsify/plugins/zoom-image.min.js" \
  "https://cdn.jsdelivr.net/npm/docsify@4/lib/plugins/zoom-image.min.js"

echo "下载 Prism 代码高亮..."
# Prism 主题
curl -o "$ASSETS_DIR/prism/themes/prism-dracula.min.css" \
  "https://cdn.jsdelivr.net/npm/prismjs@1/themes/prism-dracula.min.css"

# Prism 语言组件
for lang in clike c cpp bash python ini makefile; do
  echo "  下载 prism-$lang..."
  curl -o "$ASSETS_DIR/prism/components/prism-$lang.min.js" \
    "https://cdn.jsdelivr.net/npm/prismjs@1/components/prism-$lang.min.js"
done

echo "下载第三方插件..."
# PlantUML 插件
curl -o "$ASSETS_DIR/plugins/docsify-plantuml.min.js" \
  "https://unpkg.com/docsify-plantuml/dist/docsify-plantuml.min.js"

# 复制代码插件
curl -o "$ASSETS_DIR/plugins/docsify-copy-code.min.js" \
  "https://cdn.jsdelivr.net/npm/docsify-copy-code@2/dist/docsify-copy-code.min.js"

# 分页插件
curl -o "$ASSETS_DIR/plugins/docsify-pagination.min.js" \
  "https://cdn.jsdelivr.net/npm/docsify-pagination@2/dist/docsify-pagination.min.js"

echo "✅ 所有资源下载完成！"
echo "资源目录: $ASSETS_DIR/"
echo "总大小: $(du -sh $ASSETS_DIR | cut -f1)"
```

运行脚本：

```bash
cd docs
chmod +x download_assets.sh
./download_assets.sh
```

#### 第二步：修改 index.html

将所有 CDN 链接改为本地路径：

```html
<!DOCTYPE html>
<html lang="zh-CN">
<head>
  <meta charset="UTF-8">
  <title>MSF 文档</title>
  
  <!-- 本地资源 -->
  <link rel="stylesheet" href="assets/docsify/themes/vue.css">
  <link rel="stylesheet" href="assets/prism/themes/prism-dracula.min.css">
</head>
<body>
  <div id="app">加载中...</div>
  
  <script>
    window.$docsify = {
      // ... 配置不变 ...
      plantuml: {
        // 使用本地 PlantUML 服务器
        serverPath: 'http://localhost:8080/plantuml'
      }
    }
  </script>
  
  <!-- 本地资源 -->
  <script src="assets/docsify/docsify.min.js"></script>
  <script src="assets/docsify/plugins/search.min.js"></script>
  <script src="assets/prism/components/prism-clike.min.js"></script>
  <script src="assets/prism/components/prism-c.min.js"></script>
  <script src="assets/prism/components/prism-cpp.min.js"></script>
  <script src="assets/prism/components/prism-bash.min.js"></script>
  <script src="assets/prism/components/prism-python.min.js"></script>
  <script src="assets/prism/components/prism-ini.min.js"></script>
  <script src="assets/prism/components/prism-makefile.min.js"></script>
  <script src="assets/plugins/docsify-plantuml.min.js"></script>
  <script src="assets/plugins/docsify-copy-code.min.js"></script>
  <script src="assets/plugins/docsify-pagination.min.js"></script>
  <script src="assets/docsify/plugins/zoom-image.min.js"></script>
</body>
</html>
```

#### 第三步：本地 PlantUML 服务

```bash
# 使用 Docker 运行
docker run -d \
  --name plantuml-server \
  -p 8080:8080 \
  --restart=unless-stopped \
  plantuml/plantuml-server:latest
```

#### 第四步：验证离线运行

1. **断开网络**或使用浏览器离线模式
2. **启动本地服务**：`./serve.sh`
3. **访问文档**：`http://localhost:3000`
4. **检查开发者工具**：Network 标签应该只有 `localhost` 请求

### 本地化后的目录结构

```
docs/
├── assets/                          # 第三方资源（约 200-300KB）
│   ├── docsify/
│   │   ├── docsify.min.js          # ~20KB
│   │   ├── themes/
│   │   │   └── vue.css             # ~10KB
│   │   └── plugins/
│   │       ├── search.min.js       # ~15KB
│   │       └── zoom-image.min.js   # ~5KB
│   ├── prism/
│   │   ├── themes/
│   │   │   └── prism-dracula.min.css  # ~5KB
│   │   └── components/
│   │       ├── prism-clike.min.js     # ~3KB
│   │       ├── prism-c.min.js         # ~2KB
│   │       ├── prism-cpp.min.js       # ~5KB
│   │       └── ...
│   └── plugins/
│       ├── docsify-plantuml.min.js    # ~10KB
│       ├── docsify-copy-code.min.js   # ~5KB
│       └── docsify-pagination.min.js  # ~8KB
├── index.html                       # 修改后的入口文件
├── download_assets.sh               # 资源下载脚本
├── serve.sh                         # 本地服务脚本
└── ...（其他文档文件）
```

### CDN vs 本地化对比

| 特性 | CDN 方案 | 本地化方案 |
|------|----------|-----------|
| 网络依赖 | ✅ 需要外网 | ❌ 完全离线 |
| 首次加载 | 🐌 较慢 | 🚀 快速 |
| 可靠性 | ⚠️ 依赖 CDN | ✅ 完全可控 |
| 维护成本 | ✅ 低 | ⚠️ 需定期更新 |
| 部署大小 | ✅ 几 KB | ⚠️ +200-300KB |
| 内网环境 | ❌ 不可用 | ✅ 完美支持 |
| 安全性 | ⚠️ 依赖第三方 | ✅ 完全自主 |
| 浏览器缓存 | ✅ 跨站共享 | ⚠️ 仅本站 |

---

## 最佳实践

### 1. 文档组织

#### 使用清晰的目录结构

```
docs/
├── guide/           # 用户指南
│   ├── README.md
│   ├── getting-started.md
│   └── advanced.md
├── api/            # API 参考
│   ├── README.md
│   └── core.md
├── tutorial/       # 教程
│   └── hello-world.md
├── examples/       # 示例
│   └── basic.md
└── faq/           # 常见问题
    └── README.md
```

#### 使用有意义的文件名

```
✅ 好的命名
  - getting-started.md
  - api-reference.md
  - hello-world-tutorial.md

❌ 不好的命名
  - page1.md
  - doc.md
  - temp.md
```

### 2. Markdown 编写规范

#### 使用标准 Markdown 语法

```markdown
# 一级标题（页面标题）

## 二级标题（主要章节）

### 三级标题（子章节）

**粗体** 和 *斜体*

- 无序列表
- 项目 2

1. 有序列表
2. 项目 2

[链接文本](/path/to/page)

![图片描述](images/pic.png)
```

#### 代码块指定语言

````markdown
```cpp
#include <iostream>
int main() {
    std::cout << "Hello World!" << std::endl;
    return 0;
}
```

```bash
npm install
npm start
```
````

#### 使用提示框

```markdown
> **注意**：这是一个重要提示。

> **警告**：这个操作不可逆！

> **提示**：你可以使用快捷键 Ctrl+S 保存。
```

### 3. 链接规范

#### 使用绝对路径

```markdown
✅ 推荐
[介绍](/guide/introduction)
[API 文档](/api/core)

❌ 不推荐
[介绍](../guide/introduction)
[API 文档](./api/core)
```

#### 文件扩展名可选

```markdown
# 两种写法都可以
[介绍](/guide/introduction.md)
[介绍](/guide/introduction)
```

### 4. 侧边栏组织

使用嵌套结构：

```markdown
<!-- _sidebar.md -->
- 入门
  - [介绍](/guide/introduction)
  - [快速开始](/guide/quick-start)
  - [安装](/guide/installation)

- 核心概念
  - [架构设计](/guide/architecture)
  - [插件系统](/guide/plugins)

- API 参考
  - [核心 API](/api/core)
  - [工具函数](/api/utils)

- 教程
  - [Hello World](/tutorial/hello-world)
  - [进阶教程](/tutorial/advanced)
```

### 5. 图片处理

#### 放在专门的目录

```
docs/
├── images/
│   ├── architecture.png
│   ├── logo.svg
│   └── screenshots/
│       └── demo.png
```

#### 引用图片

```markdown
![架构图](images/architecture.png)
![Logo](images/logo.svg ':size=100x100')
![截图](images/screenshots/demo.png ':class=img-border')
```

### 6. 性能优化

#### 图片优化

- 使用合适的格式（PNG/JPG/SVG）
- 压缩图片大小
- 使用 WebP 格式（现代浏览器）

#### 懒加载图片

```markdown
![大图](images/large.png ':loading=lazy')
```

#### 分割大文档

将超长文档分割成多个小文件：

```
api/
├── README.md        # API 概览
├── core.md         # 核心 API
├── plugins.md      # 插件 API
└── utils.md        # 工具 API
```

### 7. SEO 优化

#### 使用有意义的标题

```markdown
# MSF 框架 - 遥感影像处理框架

## 快速开始

本节介绍如何快速上手 MSF 框架...
```

#### 添加元描述

在 `index.html` 中：

```html
<meta name="description" content="MSF 遥感影像处理框架技术文档">
<meta name="keywords" content="MSF,GStreamer,遥感,影像处理">
```

### 8. 版本管理

#### 记录变更

创建 `CHANGELOG.md`：

```markdown
# 变更日志

## v2.0.0 (2024-01-15)

### 新增
- 添加 YOLOv8 检测插件
- 支持 DeepSort 跟踪

### 改进
- 优化性能 30%

### 修复
- 修复内存泄漏问题
```

#### 文档版本

如需支持多版本文档，可使用子目录：

```
docs/
├── v1/
│   └── README.md
├── v2/
│   └── README.md
└── README.md  # 指向最新版本
```

---

## 常见问题

### 1. 如何解决 CORS 问题？

**问题**：直接用 `file://` 协议打开 `index.html` 无法加载 Markdown 文件。

**原因**：浏览器的同源策略阻止本地文件的 AJAX 请求。

**解决方案**：

```bash
# 方法 1: 使用 Python HTTP 服务器
python3 -m http.server 3000

# 方法 2: 使用 Docsify CLI
npx docsify serve .

# 方法 3: 使用 VS Code Live Server 扩展
```

### 2. 搜索功能不工作？

**问题**：搜索框没有结果。

**可能原因**：
1. 搜索索引尚未构建完成（首次加载）
2. 插件未正确加载

**解决方案**：

```html
<!-- 确保引入了搜索插件 -->
<script src="//cdn.jsdelivr.net/npm/docsify@4/lib/plugins/search.min.js"></script>

<!-- 检查配置 -->
<script>
window.$docsify = {
  search: {
    paths: 'auto',
    depth: 6,
  }
}
</script>
```

### 3. PlantUML 图表不显示？

**问题**：PlantUML 代码块显示为文本。

**可能原因**：
1. 插件未加载
2. PlantUML 服务器无法访问

**解决方案**：

```html
<!-- 确保引入插件 -->
<script src="//unpkg.com/docsify-plantuml/dist/docsify-plantuml.min.js"></script>

<!-- 或使用本地服务器 -->
<script>
window.$docsify = {
  plantuml: {
    serverPath: 'http://localhost:8080/plantuml'
  }
}
</script>
```

### 4. 代码高亮不正确？

**问题**：某些语言的代码没有高亮。

**原因**：未加载对应语言的 Prism 组件。

**解决方案**：

```html
<!-- 加载需要的语言组件 -->
<script src="//cdn.jsdelivr.net/npm/prismjs@1/components/prism-cpp.min.js"></script>
<script src="//cdn.jsdelivr.net/npm/prismjs@1/components/prism-python.min.js"></script>
```

查看支持的语言：https://prismjs.com/#supported-languages

### 5. 侧边栏没有显示？

**问题**：侧边栏不可见。

**可能原因**：
1. 未创建 `_sidebar.md`
2. 未启用侧边栏配置

**解决方案**：

```javascript
// 确保配置中启用
window.$docsify = {
  loadSidebar: true,  // 启用侧边栏
}
```

```markdown
<!-- 创建 _sidebar.md -->
- [首页](/)
- [指南](/guide/)
```

### 6. 图片无法显示？

**问题**：Markdown 中的图片显示为空。

**可能原因**：路径不正确。

**解决方案**：

```markdown
<!-- 使用相对于 docs 目录的路径 -->
![图片](images/pic.png)

<!-- 或使用绝对路径 -->
![图片](/images/pic.png)
```

### 7. 样式错乱？

**问题**：页面样式不正常。

**可能原因**：CSS 文件加载失败。

**解决方案**：

1. 检查网络连接
2. 清除浏览器缓存
3. 检查 CDN 是否可访问
4. 使用本地化资源

### 8. 如何部署到 GitHub Pages？

**步骤**：

1. 将文档放在 `docs/` 目录
2. 推送到 GitHub
3. 在仓库设置中启用 GitHub Pages
4. 选择 `main` 分支的 `/docs` 目录

**访问**：`https://username.github.io/repo/`

### 9. 如何设置默认路由？

**问题**：希望访问根路径时显示特定页面。

**解决方案**：

```javascript
window.$docsify = {
  homepage: 'guide/introduction.md',  // 设置首页
}
```

### 10. 如何自定义 404 页面？

创建 `_404.md`：

```markdown
# 404 - 页面未找到

抱歉，你访问的页面不存在。

[返回首页](/)
```

启用配置：

```javascript
window.$docsify = {
  notFoundPage: true,
}
```

---

## 部署方案

### 1. GitHub Pages

```bash
# 推送代码
git add docs/
git commit -m "Update documentation"
git push origin main

# 在 GitHub 仓库设置中启用 Pages
# Settings > Pages > Source: main branch > /docs folder
```

### 2. Nginx

```nginx
server {
    listen 80;
    server_name docs.example.com;
    
    root /path/to/docs;
    index index.html;
    
    location / {
        try_files $uri $uri/ /index.html;
    }
}
```

### 3. Apache

```apache
<VirtualHost *:80>
    ServerName docs.example.com
    DocumentRoot /path/to/docs
    
    <Directory /path/to/docs>
        Options Indexes FollowSymLinks
        AllowOverride All
        Require all granted
        
        RewriteEngine On
        RewriteBase /
        RewriteCond %{REQUEST_FILENAME} !-f
        RewriteCond %{REQUEST_FILENAME} !-d
        RewriteRule . /index.html [L]
    </Directory>
</VirtualHost>
```

### 4. Docker

创建 `Dockerfile`：

```dockerfile
FROM nginx:alpine

# 复制文档到 nginx 目录
COPY docs/ /usr/share/nginx/html/

# 配置 nginx
COPY nginx.conf /etc/nginx/conf.d/default.conf

EXPOSE 80

CMD ["nginx", "-g", "daemon off;"]
```

构建和运行：

```bash
docker build -t my-docs .
docker run -d -p 80:80 my-docs
```

---

## 资源链接

### 官方文档

- [Docsify 官网](https://docsify.js.org/)
- [Docsify GitHub](https://github.com/docsifyjs/docsify)
- [插件列表](https://docsify.js.org/#/plugins)

### 相关工具

- [Prism.js](https://prismjs.com/) - 代码高亮
- [PlantUML](https://plantuml.com/) - UML 图表
- [Markdown 语法指南](https://www.markdownguide.org/)

### 主题和插件

- [docsify-themeable](https://github.com/jhildenbiddle/docsify-themeable)
- [docsify-tabs](https://github.com/jhildenbiddle/docsify-tabs)
- [docsify-katex](https://github.com/upupming/docsify-katex)

---

## 总结

Docsify 是一个轻量级、易用的文档生成工具，特别适合：

✅ 快速搭建项目文档  
✅ 技术博客和知识库  
✅ 开源项目文档  
✅ 团队内部文档  
✅ 教程和指南  

**核心优势**：
- 无需构建，实时渲染
- 部署简单，只需静态文件服务器
- 插件丰富，功能强大
- 支持本地化部署，适用于内网环境

**开始使用**：

```bash
# 1. 创建目录
mkdir my-docs && cd my-docs

# 2. 创建 index.html 和 README.md

# 3. 启动服务
python3 -m http.server 3000

# 4. 访问 http://localhost:3000
```

**Happy Documenting! 📚**


