# 算法工厂模式

MSF 使用工厂模式管理算法处理器的注册和创建。

## 核心概念

### AlgorithmFactory

单例模式的工厂类，负责：
- 注册算法处理器类型
- 创建处理器实例
- 管理 GStreamer 元素信息

### 自动注册

使用 `DEFINE_GST_ALGORITHM_ELEMENT` 宏自动完成注册：

```cpp
DEFINE_GST_ALGORITHM_ELEMENT(
    msf::MyProcessor,        // 处理器类
    "myalgorithm",          // 算法类型名
    MyAlgorithm,            // GStreamer 元素类名
    my_algorithm,           // 小写元素名
    MY_ALGORITHM,           // 大写元素名
    "My Algorithm",         // 显示名称
    "Filter/Video",         // 分类
    "Description",          // 描述
    "Author"                // 作者
);
```

## 工作原理

详见 [架构设计](/guide/architecture) 文档中的"插件加载机制"部分。

> **注**: 完整文档正在编写中。

