
### obsidian中配置plantuml

- stpe1：安装[JSDK](https://www.oracle.com/java/technologies/downloads/)
运行 java -version 来确认是否安装成功
- step2：下载[PlantUML](https://plantuml.com/download)
放到指定路径下 `D:\Program Files\plantuml\plantuml.jar`
- srep3: 安装[Graphviz ](https://graphviz.org/download/)
并下载 64位的 EXE 安装程序。文件名类似于 graphviz-13.0.1 (64-bit) EXE insta
ller
`dot -V` 检测安装成功
- step4: Obsidian 安装 PlantUML插件
插件配置 ` Dot Path`和`Local JAR`

### vscode中让md文档预览也能执行plantuml
- Markdown-preview-enhanced: Plantuml Jar Path选项中填写plantuml的路径：`/opt/homebrew/bin/plantuml`

- Markdown-preview-enhanced: Plantuml Server选项中填写服务器地址：https://www.plantuml.com/plantuml


Demo：
```plantuml

@startuml

class Object << general >>
Object <|--- ArrayList

note top of Object : In java, every class\nextends this one.

note "This is a floating note" as N1
note "This note is connected\nto several objects." as N2
Object .. N2
N2 .. ArrayList

class Foo
note left: On last defined class

@enduml
```
