# 元数据系统 API

MSF 使用 GStreamer 的 GstMeta 机制传递元数据。

## RsImageMeta

```cpp
class RsImageMeta {
public:
    // 地理信息
    std::array<double, 6> geo_transform;
    std::string projection;
    std::string coordinate_system;
    
    // 影像参数
    uint32_t width;
    uint32_t height;
    uint32_t band_count;
    uint32_t pixel_depth;
    GstVideoFormat format;
    
    // 传感器信息
    std::string sensor_name;
    std::string satellite_name;
    GstClockTime acquisition_time;
};
```

## 操作方法

### 添加元数据

```cpp
void UpdateMeta(RsImageMeta& meta) override {
    meta.sensor_name = "MySensor";
    meta.width = 1920;
    meta.height = 1080;
}
```

详见 [架构设计](/guide/architecture) 中的"元数据系统"部分。

