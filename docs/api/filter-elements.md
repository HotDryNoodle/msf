# Filter Elements API

Filter Elements 负责影像处理和算法执行。

## AlgorithmElement

所有算法 Filter 的基类。

### 通用属性

- `algorithm-type`: 算法类型名称
- `enabled`: 是否启用处理
- `add-metadata`: 是否添加元数据
- `pass-through`: 是否直通模式

### 子类实现

- YOLOv8Detection
- DeepSortTracking
- ImageFilterTest

详见各个示例文档和 [架构设计](/guide/architecture)。

> **注**: 完整 API 文档正在编写中。

