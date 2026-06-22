project('gstreamer_deps', 'c', 
        meson_version: '>= 1.6.0', 
        license: 'LGPL-2.1+')

# ===== 依赖查找策略 =====
gst_req_version = '>= 1.16.0'

# 系统级依赖查找
gst_dep = dependency('gstreamer-1.0', 
                     version: gst_req_version, 
                     required: false,
                     static: false)
gst_base_dep = dependency('gstreamer-base-1.0', 
                         version: gst_req_version, 
                         required: false,
                         static: false)
gst_video_dep = dependency('gstreamer-video-1.0', 
                          version: gst_req_version, 
                          required: false,
                          static: false)

# ===== 验证依赖完整性 =====
required_deps = {
    'gstreamer-1.0': gst_dep,
    'gstreamer-base-1.0': gst_base_dep, 
    'gstreamer-video-1.0': gst_video_dep
}

foreach dep_name, dep_obj : required_deps
    if not dep_obj.found()
        error('GStreamer依赖 @0@ 未找到'.format(dep_name))
    endif
endforeach

# ===== 统一依赖接口输出 =====
gstreamer_summary = {
    'Core Version': gst_dep.version(),
    'Base Version': gst_base_dep.version(),
    'Video Version': gst_video_dep.version(),
    'Installation': gst_dep.found() ? 'System' : 'Subproject'
}

summary(gstreamer_summary, section: 'GStreamer Dependencies')
