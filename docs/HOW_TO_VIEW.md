# 如何查看本地文档

MSF 文档网站使用 Docsify 构建，可以通过以下几种方式在本地查看。

## 方法 1: 使用 Python 简易服务器（推荐）

最简单的方法，不需要安装额外工具。

```bash
# 进入 docs 目录
cd docs

# Python 3
python3 -m http.server 3000

# 或 Python 2
python -m SimpleHTTPServer 3000
```

然后在浏览器中打开：`http://localhost:3000`

## 方法 2: 使用 Docsify CLI

提供更好的开发体验，支持热重载。

### 安装 Docsify CLI

```bash
# 使用 npm
npm install -g docsify-cli

# 或使用 yarn
yarn global add docsify-cli
```

### 启动服务器

```bash
# 在项目根目录
docsify serve docs

# 或指定端口
docsify serve docs --port 3000
```

然后在浏览器中打开：`http://localhost:3000`

## 方法 3: 使用其他静态服务器

### live-server

```bash
# 安装
npm install -g live-server

# 启动
cd docs
live-server
```

### http-server

```bash
# 安装
npm install -g http-server

# 启动
cd docs
http-server -p 3000
```

### VS Code Live Server 扩展

1. 安装 "Live Server" 扩展
2. 右键点击 `docs/index.html`
3. 选择 "Open with Live Server"

## 部署到生产环境

### 部署到 GitHub Pages

1. **创建 GitHub Pages 分支**

```bash
# 创建 gh-pages 分支
git checkout -b gh-pages

# 只保留 docs 目录
git rm -rf --cached .
git add docs/
git commit -m "Deploy documentation"

# 推送到 GitHub
git push origin gh-pages
```

2. **在 GitHub 仓库设置中启用 GitHub Pages**

- 进入仓库的 Settings
- 找到 Pages 部分
- Source 选择 `gh-pages` 分支，目录选择 `/docs`
- 保存设置

3. **访问文档**

文档将在以下地址可用：
```
https://<username>.github.io/<repository>/
```

### 部署到静态服务器

#### 使用 Nginx

```nginx
server {
    listen 80;
    server_name docs.example.com;
    
    root /path/to/msf/docs;
    index index.html;
    
    location / {
        try_files $uri $uri/ /index.html;
    }
}
```

#### 使用 Apache

```apache
<VirtualHost *:80>
    ServerName docs.example.com
    DocumentRoot /path/to/msf/docs
    
    <Directory /path/to/msf/docs>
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

## 自定义配置

### 修改主题

编辑 `docs/index.html`，更改主题 CSS：

```html
<!-- 默认主题 -->
<link rel="stylesheet" href="//cdn.jsdelivr.net/npm/docsify@4/lib/themes/vue.css">

<!-- 其他主题 -->
<!-- <link rel="stylesheet" href="//cdn.jsdelivr.net/npm/docsify@4/lib/themes/buble.css"> -->
<!-- <link rel="stylesheet" href="//cdn.jsdelivr.net/npm/docsify@4/lib/themes/dark.css"> -->
<!-- <link rel="stylesheet" href="//cdn.jsdelivr.net/npm/docsify@4/lib/themes/pure.css"> -->
```

### 自定义样式

在 `docs/index.html` 的 `<style>` 标签中添加自定义 CSS：

```html
<style>
    :root {
      --theme-color: #2c3e50;  /* 主题颜色 */
    }
    
    /* 其他自定义样式 */
</style>
```

### 配置选项

编辑 `docs/index.html` 中的 `window.$docsify` 配置：

```javascript
window.$docsify = {
    name: 'MSF 框架',
    repo: 'your-github-repo',
    loadSidebar: true,
    subMaxLevel: 3,
    // ... 更多配置
}
```

查看 [Docsify 配置文档](https://docsify.js.org/#/configuration) 了解所有选项。

## 故障排除

### 问题 1: PlantUML 图表不显示

**原因**: 网络问题或 CDN 加载失败

**解决方法**:
- 检查网络连接
- 尝试刷新页面
- 检查浏览器控制台的错误信息

### 问题 2: 搜索功能不工作

**原因**: 可能是首次加载，搜索索引尚未构建

**解决方法**:
- 等待几秒钟让索引构建完成
- 刷新页面重试

### 问题 3: 页面样式错乱

**原因**: CSS 文件加载失败

**解决方法**:
- 检查网络连接
- 清除浏览器缓存
- 确认 CDN 可访问

### 问题 4: 相对链接不工作

**原因**: 使用了错误的路径格式

**解决方法**:
- 确保链接以 `/` 开头（如 `/guide/introduction`）
- 不要使用 `../` 相对路径
- 检查文件是否存在

## 贡献文档

### 添加新页面

1. 在相应目录创建 Markdown 文件
2. 更新 `docs/_sidebar.md` 添加导航链接
3. 提交更改

### 文档编写规范

- 使用 Markdown 语法
- 代码块指定语言（\`\`\`cpp, \`\`\`bash 等）
- 图表使用 PlantUML 语法
- 链接使用绝对路径（如 `/guide/introduction`）

### 本地预览

在提交前，务必本地预览确认：

```bash
cd docs
python3 -m http.server 3000
# 在浏览器中检查所有更改
```

## 更多资源

- [Docsify 官方文档](https://docsify.js.org/)
- [Markdown 语法指南](https://www.markdownguide.org/)
- [PlantUML 文档](https://plantuml.com/)

