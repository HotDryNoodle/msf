# IAlgorithmProcessor 接口

`IAlgorithmProcessor` 是所有算法处理器的基类接口。

## 接口定义

```cpp
namespace msf {

class IAlgorithmProcessor {
public:
    virtual ~IAlgorithmProcessor() = default;
    
    // 核心处理方法
    virtual GstFlowReturn ProcessFrame(
        GstVideoFrame& in_frame,
        GstVideoFrame& out_frame) = 0;
    
    // 元数据更新
    virtual void UpdateMeta(RsImageMeta& meta) = 0;
    
    // 视频信息配置
    virtual bool SetInfo(
        GstVideoInfo& in_info,
        GstVideoInfo& out_info) = 0;
    
    // 生命周期管理
    virtual bool Start() { return true; }
    virtual bool Stop() { return true; }
    
    // 属性系统
    virtual PropertyDefinitions GetPropertyDefinitions() const = 0;
    virtual bool SetProperty(
        const std::string& name,
        const PropertyValue& value) = 0;
    virtual PropertyValue GetProperty(
        const std::string& name) const = 0;
};

} // namespace msf
```

## 核心方法

### ProcessFrame

处理单帧视频数据。

**参数**:
- `in_frame`: 输入视频帧
- `out_frame`: 输出视频帧

**返回值**:
- `GST_FLOW_OK`: 处理成功
- `GST_FLOW_ERROR`: 处理失败

### UpdateMeta

更新帧的元数据信息。

### SetInfo

配置视频信息（分辨率、格式等）。

## 完整示例

参考 [Hello MSF Filter 教程](/tutorial/hello-filter)。

## 相关文档

- [属性系统 API](/api/property-system)
- [元数据系统 API](/api/metadata-system)

