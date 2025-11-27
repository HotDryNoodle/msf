```plantuml
@startuml
!theme aws-orange
title GStreamer videofilter 格式协商阶段 —— set_info() 触发流程

actor "下游 sink"        as sink
participant "videofilter" as vf
participant "上游 src"    as src
== 1. 下游提出固定 caps ==
sink -> vf : gst_pad_query_caps()
activate vf
vf -> vf : 生成自身模板 caps\n(如 video/x-raw,format={RGB,NV12,...})
vf --> sink: 返回允许 caps
deactivate vf

== 2. 下游尝试固定 ==
sink -> vf : gst_pad_set_caps(outcaps)
activate vf
vf -> vf : gst_video_filter_set_caps()\n内部校验 outcaps 是否合法
vf -> vf : 调用 gst_video_filter_negotiate()

== 3. 向上游提议输入 caps ==
vf -> src : gst_pad_query_caps()
src --> vf : 返回 src 支持的 caps
vf -> vf : 选择第一个交集 incaps\n满足 transform_caps(incaps→outcaps)
vf -> src : gst_pad_peer_query_accept_caps(incaps)

== 4. 上游固定输入 caps ==
src -> vf : gst_pad_set_caps(incaps)
activate vf
note right
此时框架已拿到最终 incaps / outcaps
end note
vf -> vf : gst_video_info_from_caps() 生成 in_info / out_info
vf -> vf : gst_my_filter_set_info(incaps, in_info,\n                        outcaps, out_info, NULL)
alt set_info 返回 TRUE
    vf -> vf : 内部初始化 stride 表、分配缓冲\n标记 negotiated=TRUE
    vf --> src : 接受 caps，协商完成
else set_info 返回 FALSE
    vf --> src : 拒绝 caps，框架继续尝试下一组 caps
end
deactivate vf

== 5. 向下游确认 ==
vf -> sink : gst_pad_push_event(GST_EVENT_CAPS)
sink --> vf : 确认
@enduml
```