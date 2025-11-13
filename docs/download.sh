# 创建目录
mkdir -p assets/{css,js,plantuml}

# 1. CSS
curl -L https://cdn.jsdelivr.net/npm/docsify@4/lib/themes/vue.css \
     -o assets/css/docsify-vue.css
curl -L https://cdn.jsdelivr.net/npm/prismjs@1/themes/prism-dracula.min.css \
     -o assets/css/prism-dracula.css

# 2. Docsify 核心 + 官方插件
curl -L https://cdn.jsdelivr.net/npm/docsify@4/lib/docsify.min.js \
     -o assets/js/docsify.min.js
curl -L https://cdn.jsdelivr.net/npm/docsify@4/lib/plugins/search.min.js \
     -o assets/js/search.min.js
curl -L https://cdn.jsdelivr.net/npm/docsify@4/lib/plugins/zoom-image.min.js \
     -o assets/js/zoom-image.min.js

# 3. 第三方插件
curl -L https://cdn.jsdelivr.net/npm/docsify-copy-code@2/dist/docsify-copy-code.min.js \
     -o assets/js/docsify-copy-code.min.js
curl -L https://cdn.jsdelivr.net/npm/docsify-pagination@2/dist/docsify-pagination.min.js \
     -o assets/js/docsify-pagination.min.js

# 4. Prism 语言包（按需）
for lang in clike c cpp bash python ini makefile; do
  curl -L https://cdn.jsdelivr.net/npm/prismjs@1/components/prism-${lang}.min.js \
       -o assets/js/prism-${lang}.min.js
done

# 5. PlantUML 渲染器
curl -L https://unpkg.com/docsify-plantuml/dist/docsify-plantuml.min.js \
     -o assets/js/docsify-plantuml.min.js