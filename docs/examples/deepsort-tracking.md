# DeepSort 多目标追踪示例

DeepSort 是一个强大的多目标追踪算法，结合了目标检测和特征匹配。

## 功能特性

- 结合 YOLOv8 目标检测
- OSNet 深度特征提取
- Kalman 滤波器预测
- 匈牙利算法关联
- 稳定的 ID 分配

## 快速开始

```bash
cd tests/mp4_filter
./mp4_mps_deepsort.sh
```

## 配置参数

| 属性 | 类型 | 默认值 | 描述 |
|-----|------|--------|------|
| `detect-model-path` | String | - | YOLOv8 检测模型路径 |
| `feature-model-path` | String | - | OSNet 特征模型路径 |
| `max-cosine-distance` | Float | 0.2 | 最大余弦距离 |
| `nn-budget` | Integer | 100 | 特征向量预算 |
| `max-age` | Integer | 30 | 最大丢失帧数 |

## 详细文档

完整文档请参考 `tests/mp4_filter/README_deepsort.md`。

## 相关资源

- [YOLOv8 检测](/examples/yolov8-detection)
- [管道示例](/examples/pipeline-examples)

> **注**: 完整示例文档正在编写中。参考测试脚本了解更多。

