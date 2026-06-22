# MSF Logger System 设计文档

MSF Logger System 是一个基于 spdlog 的高性能日志系统，提供异步写入、格式化、多目标输出（文件、控制台、syslog）、多等级等功能。同时利用 GStreamer 提供的 `gst_debug_add_log_function()` API，将 GStreamer 日志无缝重定向到统一的日志系统。

## 1. 设计目标

- **统一日志管理**：MSF 内部日志与 GStreamer 日志统一输出
- **高性能**：基于 spdlog 异步队列，避免 I/O 阻塞业务逻辑
- **灵活配置**：支持运行时动态调整日志等级、输出目标
- **分类管理**：类似 GStreamer 的 `GST_DEBUG_CATEGORY`，为各模块提供独立的日志分类
- **易于使用**：提供简洁的宏接口 `MSF_XXX`

## 2. 系统架构

### 2.1 整体架构

```plantuml
@startuml MSF_Logger_System_Architecture
!theme aws-orange

!define MODULE(name,path) rectangle "name" as path

package "MSF Logger System" {
    
    package "Public API Layer" <<Folder>> {
        MODULE(MSF_XXX 宏接口, MacroAPI)
        MODULE(LogCategory, LogCat)
    }
    
    package "Core Layer" <<Folder>> {
        MODULE(MsfLogger, Logger) 
        MODULE(LogCategoryRegistry, Registry)
        MODULE(GstLogBridge, Bridge)
    }
    
    package "Backend Layer" <<Folder>> {
        MODULE(spdlog::async_logger, AsyncLogger)
        MODULE(spdlog::sinks, Sinks)
    }
}

package "External" {
    MODULE(GStreamer Debug, GstDebug)
    MODULE(Console, Console)
    MODULE(File, File)
    MODULE(Syslog, Syslog)
}

MacroAPI --> Logger : 调用
MacroAPI --> LogCat : 使用分类
LogCat --> Registry : 注册/查询
Logger --> AsyncLogger : 委托写入
Bridge --> Logger : 转发日志
GstDebug --> Bridge : gst_debug_add_log_function
AsyncLogger --> Sinks : 分发
Sinks --> Console
Sinks --> File
Sinks --> Syslog

@enduml
```

### 2.2 模块职责

| 模块 | 职责 |
|------|------|
| **MSF_XXX 宏接口** | 对外暴露的日志调用入口，提供编译期文件/行号捕获 |
| **MsfLogger** | 单例核心类，管理 spdlog logger 实例和全局配置 |
| **LogCategory** | 日志分类定义，包含名称、描述、当前等级 |
| **LogCategoryRegistry** | 分类注册表，管理所有 LogCategory 实例 |
| **GstLogBridge** | GStreamer 日志桥接器，拦截 GST 日志并转发 |

### 2.3 类图设计

```plantuml
@startuml MSF_Logger_Class_Diagram
!theme aws-orange

enum LogLevel {
    TRACE = 0
    DEBUG = 1
    INFO = 2
    WARNING = 3
    ERROR = 4
    FATAL = 5
    OFF = 6
}

class LogCategory {
    - name_ : std::string
    - description_ : std::string
    - level_ : LogLevel
    - enabled_ : bool
    --
    + LogCategory(name, desc, level)
    + GetName() : const std::string&
    + GetDescription() : const std::string&
    + GetLevel() : LogLevel
    + SetLevel(level) : void
    + IsEnabled() : bool
    + SetEnabled(enabled) : void
}

class LogCategoryRegistry <<singleton>> {
    - categories_ : std::unordered_map<std::string, LogCategory*>
    - mutex_ : std::mutex
    --
    + {static} GetInstance() : LogCategoryRegistry&
    + Register(category : LogCategory*) : void
    + Find(name) : LogCategory*
    + GetAll() : std::vector<LogCategory*>
    + SetLevelForAll(level) : void
}

class MsfLogger <<singleton>> {
    - logger_ : std::shared_ptr<spdlog::async_logger>
    - sinks_ : std::vector<spdlog::sink_ptr>
    - initialized_ : bool
    - global_level_ : LogLevel
    --
    + {static} GetInstance() : MsfLogger&
    + Initialize(config : LogConfig) : bool
    + Shutdown() : void
    + Log(level, cat, file, line, func, msg) : void
    + SetGlobalLevel(level) : void
    + GetGlobalLevel() : LogLevel
    + AddSink(sink) : void
    + RemoveSink(sink) : void
    + Flush() : void
}

struct LogConfig {
    + async_queue_size : size_t
    + thread_pool_size : size_t
    + pattern : std::string
    + console_enabled : bool
    + file_enabled : bool
    + file_path : std::string
    + file_max_size : size_t
    + file_max_files : size_t
    + syslog_enabled : bool
    + syslog_ident : std::string
}

class GstLogBridge {
    - {static} instance_ : GstLogBridge*
    - original_handler_ : GstLogFunction
    - enabled_ : bool
    --
    + {static} Install() : void
    + {static} Uninstall() : void
    + {static} IsInstalled() : bool
    - {static} LogHandler(category, level, ...) : void
    - {static} MapGstLevel(gst_level) : LogLevel
}

LogCategoryRegistry "1" *-- "0..*" LogCategory : manages
MsfLogger ..> LogCategory : uses
MsfLogger ..> LogConfig : configured by
GstLogBridge ..> MsfLogger : forwards to

@enduml
```

### 2.4 GStreamer 日志桥接时序图

```plantuml
@startuml GST_Log_Bridge_Sequence
!theme aws-orange

participant "Application" as App
participant "GstLogBridge" as Bridge
participant "GStreamer" as GST
participant "MsfLogger" as Logger
participant "spdlog" as Spdlog
participant "Sinks" as Sinks

== 初始化阶段 ==

App -> Logger : Initialize(config)
activate Logger
Logger -> Spdlog : create async_logger
Logger -> Sinks : add console/file/syslog sinks
Logger --> App : success
deactivate Logger

App -> Bridge : Install()
activate Bridge
Bridge -> GST : gst_debug_add_log_function(LogHandler)
Bridge -> GST : gst_debug_remove_log_function_by_data(nullptr)
note right: 移除默认处理器\n避免重复输出
Bridge --> App : installed
deactivate Bridge

== 运行时日志流 ==

GST -> Bridge : LogHandler(category, level, file, func, line, object, message)
activate Bridge

Bridge -> Bridge : MapGstLevel(gst_level)
note right
    GST_LEVEL_ERROR   -> ERROR
    GST_LEVEL_WARNING -> WARNING
    GST_LEVEL_FIXME   -> WARNING
    GST_LEVEL_INFO    -> INFO
    GST_LEVEL_DEBUG   -> DEBUG
    GST_LEVEL_LOG     -> DEBUG
    GST_LEVEL_TRACE   -> TRACE
end note

Bridge -> Logger : Log(level, "GST:" + category_name, ...)
activate Logger

Logger -> Spdlog : log(level, formatted_msg)
activate Spdlog

Spdlog -> Sinks : async write
activate Sinks
Sinks --> Spdlog
deactivate Sinks

Spdlog --> Logger
deactivate Spdlog

Logger --> Bridge
deactivate Logger

Bridge --> GST
deactivate Bridge

== 关闭阶段 ==

App -> Bridge : Uninstall()
activate Bridge
Bridge -> GST : gst_debug_remove_log_function(LogHandler)
Bridge --> App : uninstalled
deactivate Bridge

App -> Logger : Shutdown()
activate Logger
Logger -> Spdlog : flush()
Logger -> Spdlog : drop_all()
Logger --> App : done
deactivate Logger

@enduml
```

### 2.5 MSF 内部日志调用时序图

```plantuml
@startuml MSF_Internal_Log_Sequence
!theme aws-orange

participant "UserCode" as User
participant "MSF_INFO Macro" as Macro
participant "LogCategory" as Cat
participant "MsfLogger" as Logger
participant "spdlog::async" as Async
participant "ThreadPool" as Pool
participant "FileSink" as File

== 带分类的日志调用 ==

User -> Macro : MSF_CAT_INFO(my_cat, "Processing frame {}", id)
activate Macro

Macro -> Cat : GetLevel()
activate Cat
Cat --> Macro : current_level
deactivate Cat

Macro -> Macro : level_check (INFO >= current_level?)
note right: 编译期/运行时等级检查\n避免不必要的格式化开销

alt 等级检查通过
    Macro -> Logger : Log(INFO, my_cat, __FILE__, __LINE__, __func__, msg)
    activate Logger
    
    Logger -> Async : log(spdlog::level::info, formatted)
    activate Async
    
    Async -> Pool : enqueue(log_msg)
    activate Pool
    Pool --> Async : queued
    deactivate Pool
    
    Async --> Logger : return immediately
    deactivate Async
    note right: 异步返回\n不阻塞调用者
    
    Logger --> Macro
    deactivate Logger
    
    ... 异步处理 ...
    
    Pool -> File : write(log_msg)
    activate File
    File --> Pool
    deactivate File
    
else 等级检查失败
    note over Macro: 直接返回，无任何开销
end

Macro --> User
deactivate Macro

@enduml
```

## 3. 接口设计

### 3.1 日志等级定义

```cpp
namespace msf {
namespace log {

enum class LogLevel : int {
    Trace = 0,    // 最详细的跟踪信息
    Debug = 1,    // 调试信息
    Info = 2,     // 一般信息
    Warning = 3,  // 警告信息
    Error = 4,    // 错误信息
    Fatal = 5,    // 致命错误
    Off = 6       // 关闭日志
};

} // namespace log
} // namespace msf
```

### 3.2 日志宏接口

#### 3.2.1 全局日志宏（无分类）

```cpp
// 基础日志宏 - 自动捕获文件、行号、函数名
#define MSF_TRACE(...)    MSF_LOG_IMPL(msf::log::LogLevel::Trace, nullptr, __VA_ARGS__)
#define MSF_DEBUG(...)    MSF_LOG_IMPL(msf::log::LogLevel::Debug, nullptr, __VA_ARGS__)
#define MSF_INFO(...)     MSF_LOG_IMPL(msf::log::LogLevel::Info, nullptr, __VA_ARGS__)
#define MSF_WARNING(...)  MSF_LOG_IMPL(msf::log::LogLevel::Warning, nullptr, __VA_ARGS__)
#define MSF_ERROR(...)    MSF_LOG_IMPL(msf::log::LogLevel::Error, nullptr, __VA_ARGS__)
#define MSF_FATAL(...)    MSF_LOG_IMPL(msf::log::LogLevel::Fatal, nullptr, __VA_ARGS__)

// 内部实现宏
#define MSF_LOG_IMPL(level, cat, fmt, ...) \
    do { \
        if (msf::log::MsfLogger::GetInstance().ShouldLog(level, cat)) { \
            msf::log::MsfLogger::GetInstance().Log( \
                level, cat, __FILE__, __LINE__, __func__, \
                fmt, ##__VA_ARGS__); \
        } \
    } while(0)
```

#### 3.2.2 分类日志宏

```cpp
// 带分类的日志宏 - 在日志前端自动输出分类名称
#define MSF_CAT_TRACE(cat, ...)   MSF_LOG_IMPL(msf::log::LogLevel::Trace, &(cat), __VA_ARGS__)
#define MSF_CAT_DEBUG(cat, ...)   MSF_LOG_IMPL(msf::log::LogLevel::Debug, &(cat), __VA_ARGS__)
#define MSF_CAT_INFO(cat, ...)    MSF_LOG_IMPL(msf::log::LogLevel::Info, &(cat), __VA_ARGS__)
#define MSF_CAT_WARNING(cat, ...) MSF_LOG_IMPL(msf::log::LogLevel::Warning, &(cat), __VA_ARGS__)
#define MSF_CAT_ERROR(cat, ...)   MSF_LOG_IMPL(msf::log::LogLevel::Error, &(cat), __VA_ARGS__)
#define MSF_CAT_FATAL(cat, ...)   MSF_LOG_IMPL(msf::log::LogLevel::Fatal, &(cat), __VA_ARGS__)
```

### 3.3 分类注册宏

```cpp
// 静态分类定义 (文件内部使用，static linkage)
#define MSF_LOG_CATEGORY_STATIC(var_name) \
    static msf::log::LogCategory var_name

// 全局分类定义 (跨文件使用)
#define MSF_LOG_CATEGORY_DEFINE(var_name) \
    msf::log::LogCategory var_name

// 外部分类声明
#define MSF_LOG_CATEGORY_EXTERN(var_name) \
    extern msf::log::LogCategory var_name

// 分类初始化 - 设置名称、描述并注册到全局注册表
#define MSF_LOG_CATEGORY_INIT(var_name, name_str, description) \
    do { \
        (var_name).Initialize(name_str, description, msf::log::LogLevel::Debug); \
        msf::log::LogCategoryRegistry::GetInstance().Register(&(var_name)); \
    } while(0)
```

### 3.4 使用示例

#### 3.4.1 在 Processor 类中使用

```cpp
// yoloseg_mps_processor.cpp

#include "msf_logger.hpp"

// 定义该文件的日志分类
MSF_LOG_CATEGORY_STATIC(yoloseg_mps_cat);

// 在某个初始化函数中初始化分类
void YoloSegMpsProcessor::ClassInit() {
    MSF_LOG_CATEGORY_INIT(yoloseg_mps_cat, "yoloseg_mps", 
                          "YOLOv8 Segmentation MPS Processor");
}

// 使用日志
bool YoloSegMpsProcessor::ProcessFrame(const cv::Mat& input, cv::Mat& output) {
    MSF_CAT_DEBUG(yoloseg_mps_cat, "Processing frame: {}x{}", 
                  input.cols, input.rows);
    
    // ... 处理逻辑 ...
    
    if (error_occurred) {
        MSF_CAT_ERROR(yoloseg_mps_cat, "Failed to process frame: {}", 
                      error_message);
        return false;
    }
    
    MSF_CAT_INFO(yoloseg_mps_cat, "Frame processed, detected {} objects", 
                 detected_count);
    return true;
}
```

#### 3.4.2 全局日志使用

```cpp
// main.cpp
#include "msf_logger.hpp"

int main() {
    // 初始化日志系统
    msf::log::LogConfig config;
    config.console_enabled = true;
    config.file_enabled = true;
    config.file_path = "msf.log";
    config.async_queue_size = 8192;
    
    msf::log::MsfLogger::GetInstance().Initialize(config);
    
    // 安装 GStreamer 日志桥接
    msf::log::GstLogBridge::Install();
    
    MSF_INFO("MSF Application started");
    
    // ... 应用逻辑 ...
    
    MSF_INFO("MSF Application shutting down");
    
    // 清理
    msf::log::GstLogBridge::Uninstall();
    msf::log::MsfLogger::GetInstance().Shutdown();
    
    return 0;
}
```

### 3.5 日志输出格式

默认日志格式：

```
[2025-12-17 10:30:45.123] [INFO] [yoloseg_mps] Processing frame: 1920x1080
[2025-12-17 10:30:45.125] [DEBUG] [GST:videodecoder] received buffer pts=1234567890
[2025-12-17 10:30:45.130] [ERROR] [deepsort_mps] Tracking failed: memory allocation error
```

格式组成：
- 时间戳（毫秒精度）
- 日志等级
- 分类名称（MSF 内部为用户定义名称，GStreamer 日志带 `GST:` 前缀）
- 日志消息

### 3.6 核心类接口

#### 3.6.1 MsfLogger 接口

```cpp
namespace msf {
namespace log {

struct MSF_API LogConfig {
    size_t async_queue_size = 8192;      // 异步队列大小
    size_t thread_pool_size = 1;          // 线程池大小
    std::string pattern = "[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] [%n] %v";
    
    bool console_enabled = true;          // 控制台输出
    bool file_enabled = false;            // 文件输出
    std::string file_path = "msf.log";    // 日志文件路径
    size_t file_max_size = 10 * 1024 * 1024;  // 单文件最大 10MB
    size_t file_max_files = 5;            // 保留文件数
    
    bool syslog_enabled = false;          // syslog 输出
    std::string syslog_ident = "msf";     // syslog 标识
};

class MSF_API MsfLogger {
public:
    static MsfLogger& GetInstance();
    
    // 生命周期管理
    bool Initialize(const LogConfig& config = LogConfig{});
    void Shutdown();
    bool IsInitialized() const;
    
    // 日志记录
    template<typename... Args>
    void Log(LogLevel level, const LogCategory* cat, 
             const char* file, int line, const char* func,
             const char* fmt, Args&&... args);
    
    // 等级检查（供宏使用）
    bool ShouldLog(LogLevel level, const LogCategory* cat) const;
    
    // 全局等级控制
    void SetGlobalLevel(LogLevel level);
    LogLevel GetGlobalLevel() const;
    
    // Sink 管理
    void AddSink(spdlog::sink_ptr sink);
    void RemoveSink(spdlog::sink_ptr sink);
    
    // 强制刷新
    void Flush();
    
private:
    MsfLogger() = default;
    ~MsfLogger() = default;
    MsfLogger(const MsfLogger&) = delete;
    MsfLogger& operator=(const MsfLogger&) = delete;
};

} // namespace log
} // namespace msf
```

#### 3.6.2 LogCategory 接口

```cpp
namespace msf {
namespace log {

class MSF_API LogCategory {
public:
    LogCategory() = default;
    LogCategory(const std::string& name, const std::string& desc, 
                LogLevel level = LogLevel::Debug);
    
    // 延迟初始化（供宏使用）
    void Initialize(const std::string& name, const std::string& desc,
                    LogLevel level = LogLevel::Debug);
    
    // Getters
    const std::string& GetName() const;
    const std::string& GetDescription() const;
    LogLevel GetLevel() const;
    bool IsEnabled() const;
    bool IsInitialized() const;
    
    // Setters
    void SetLevel(LogLevel level);
    void SetEnabled(bool enabled);
    
private:
    std::string name_;
    std::string description_;
    std::atomic<LogLevel> level_{LogLevel::Debug};
    std::atomic<bool> enabled_{true};
    std::atomic<bool> initialized_{false};
};

} // namespace log
} // namespace msf
```

#### 3.6.3 GstLogBridge 接口

```cpp
namespace msf {
namespace log {

class MSF_API GstLogBridge {
public:
    // 安装/卸载桥接
    static void Install();
    static void Uninstall();
    static bool IsInstalled();
    
    // 配置
    static void SetEnabled(bool enabled);
    static bool IsEnabled();
    
    // GStreamer 等级过滤（独立于 MSF 全局等级）
    static void SetGstMinLevel(LogLevel level);
    static LogLevel GetGstMinLevel();
    
private:
    // GStreamer 日志回调函数
    static void LogHandler(GstDebugCategory* category,
                           GstDebugLevel level,
                           const gchar* file,
                           const gchar* function,
                           gint line,
                           GObject* object,
                           GstDebugMessage* message,
                           gpointer user_data);
    
    // 等级映射
    static LogLevel MapGstLevel(GstDebugLevel gst_level);
};

} // namespace log
} // namespace msf
```

## 4. GStreamer 日志等级映射

```plantuml
@startuml GST_Level_Mapping
!theme aws-orange

rectangle "GStreamer Levels" as GST {
    rectangle "GST_LEVEL_NONE (0)" as G0
    rectangle "GST_LEVEL_ERROR (1)" as G1
    rectangle "GST_LEVEL_WARNING (2)" as G2
    rectangle "GST_LEVEL_FIXME (3)" as G3
    rectangle "GST_LEVEL_INFO (4)" as G4
    rectangle "GST_LEVEL_DEBUG (5)" as G5
    rectangle "GST_LEVEL_LOG (6)" as G6
    rectangle "GST_LEVEL_TRACE (7)" as G7
    rectangle "GST_LEVEL_MEMDUMP (9)" as G9
}

rectangle "MSF LogLevel" as MSF {
    rectangle "Off (6)" as M6
    rectangle "Fatal (5)" as M5
    rectangle "Error (4)" as M4
    rectangle "Warning (3)" as M3
    rectangle "Info (2)" as M2
    rectangle "Debug (1)" as M1
    rectangle "Trace (0)" as M0
}

G0 --> M6 : 映射
G1 --> M4 : 映射
G2 --> M3 : 映射
G3 --> M3 : 映射
G4 --> M2 : 映射
G5 --> M1 : 映射
G6 --> M1 : 映射
G7 --> M0 : 映射
G9 --> M0 : 映射

@enduml
```

## 5. 文件结构

```
source/public/
├── logger/
│   ├── msf_logger.hpp          # MsfLogger 类 + 日志宏定义
│   ├── msf_logger.cpp          # MsfLogger 实现
│   ├── log_category.hpp        # LogCategory 类 + 分类宏定义
│   ├── log_category.cpp        # LogCategory 实现
│   ├── log_category_registry.hpp  # LogCategoryRegistry 单例
│   ├── log_category_registry.cpp  # Registry 实现
│   ├── gst_log_bridge.hpp      # GstLogBridge 类
│   └── gst_log_bridge.cpp      # GstLogBridge 实现
├── meson.build                 # 更新：添加 logger 源文件和 spdlog 依赖
└── ...
```

## 6. 构建配置

### 6.1 根 meson.build 添加 spdlog 依赖

```meson
# spdlog 依赖
spdlog_dep = dependency('spdlog', required: true)
if spdlog_dep.found()
    msf_dependencies += {'spdlog_dep': spdlog_dep}
    project_config.set('HAVE_SPDLOG', true)
    message('spdlog依赖配置完成')
else
    error('spdlog依赖未找到')
endif
```

### 6.2 source/public/meson.build 更新

```meson
public_sources += [
    'logger/msf_logger.cpp',
    'logger/log_category.cpp',
    'logger/log_category_registry.cpp',
    'logger/gst_log_bridge.cpp',
]

public_headers += [
    'logger/msf_logger.hpp',
    'logger/log_category.hpp',
    'logger/log_category_registry.hpp',
    'logger/gst_log_bridge.hpp',
]

# 添加 spdlog 依赖
msf_public_lib = shared_library('msfpublic',
    public_sources,
    # ...
    dependencies : [
        # ... 现有依赖 ...
        msf_dependencies['spdlog_dep'],
    ],
    # ...
)
```

## 7. 初始化策略

由于 `msfpublic` 库是其他 MSF 模块（如 `msffilters`、`msfsink`、`msfsrc`）的依赖项，需要确保 Logger 系统在被使用前正确初始化。MSF Logger 采用**懒惰初始化 + 可选显式配置**的混合策略。

### 7.1 初始化策略设计

```plantuml
@startuml Logger_Init_Strategy
!theme aws-orange

package "懒惰初始化组件" <<Folder>> {
    rectangle "MsfLogger" as Logger
    rectangle "LogCategoryRegistry" as Registry
}

package "显式安装组件" <<Folder>> {
    rectangle "GstLogBridge" as Bridge
}

Logger --> Registry : 依赖
Bridge --> Logger : 依赖

note right of Logger
    首次调用 GetInstance() 时
    使用默认配置自动初始化
    线程安全（C++11 magic static）
end note

note right of Registry
    首次调用 GetInstance() 时
    自动创建空注册表
end note

note right of Bridge
    必须在 gst_init() 之后
    显式调用 Install()
end note

@enduml
```

### 7.2 懒惰初始化机制

MsfLogger 单例采用 C++11 的 thread-safe static local variable 实现懒惰初始化：

```cpp
// msf_logger.cpp
MsfLogger& MsfLogger::GetInstance() {
    static MsfLogger instance;  // C++11 保证线程安全
    return instance;
}

MsfLogger::MsfLogger() {
    // 使用默认配置自动初始化
    InitializeDefault();
}

void MsfLogger::InitializeDefault() {
    if (initialized_) return;
    
    LogConfig default_config;
    default_config.console_enabled = true;
    default_config.file_enabled = false;
    default_config.async_queue_size = 4096;
    
    InitializeInternal(default_config);
    initialized_ = true;
}

bool MsfLogger::Initialize(const LogConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (initialized_) {
        // 已初始化，重新配置（热更新）
        return Reconfigure(config);
    }
    
    return InitializeInternal(config);
}
```

**优势**：
- 无需显式调用初始化函数，日志宏可直接使用
- 首次使用时自动以默认配置初始化
- 应用层可随时调用 `Initialize()` 自定义配置

### 7.3 与 GStreamer 插件系统的集成

MSF 作为 GStreamer 插件集，各插件通过 `plugin_init` 函数初始化。Logger 系统的集成方式如下：

```plantuml
@startuml GST_Plugin_Init_Sequence
!theme aws-orange

participant "Application\n(gst-launch/App)" as App
participant "GStreamer" as GST
participant "msfpublic.so" as Public
participant "MsfLogger" as Logger
participant "msffilters.so" as Filters
participant "GstLogBridge" as Bridge

== 应用启动阶段 ==

App -> GST : gst_init()
activate GST
GST -> GST : 初始化核心
GST -> GST : 扫描插件目录
GST --> App : 初始化完成
deactivate GST

== 可选：应用层显式配置 Logger ==

App -> Public : 加载共享库
activate Public
Public -> Logger : GetInstance()\n(触发懒惰初始化)
activate Logger
Logger -> Logger : InitializeDefault()
Logger --> Public
deactivate Logger
Public --> App
deactivate Public

opt 应用需要自定义日志配置
    App -> Logger : Initialize(custom_config)
    activate Logger
    Logger -> Logger : Reconfigure()
    Logger --> App
    deactivate Logger
end

opt 应用需要重定向 GST 日志
    App -> Bridge : Install()
    activate Bridge
    Bridge -> GST : gst_debug_add_log_function()
    Bridge -> GST : gst_debug_remove_log_function_by_data(nullptr)
    note right: 移除默认处理器
    Bridge --> App
    deactivate Bridge
end

== 插件加载阶段 ==

App -> GST : 创建 pipeline（触发插件加载）
activate GST

GST -> Filters : plugin_init()
activate Filters

Filters -> Logger : MSF_INFO("Plugin loading...")
activate Logger
note right: Logger 已初始化\n直接使用
Logger --> Filters
deactivate Logger

Filters -> Filters : 注册 GStreamer 元素
Filters --> GST : TRUE
deactivate Filters

GST --> App : pipeline 创建完成
deactivate GST

@enduml
```

### 7.4 初始化入口点

提供一个统一的初始化函数，供应用层在 `main()` 函数开始时调用（可选）：

```cpp
// msf_logger.hpp
namespace msf {
namespace log {

/// 初始化 MSF Logger 系统（可选调用）
/// @param config 日志配置，使用默认值则传入 LogConfig{}
/// @param install_gst_bridge 是否安装 GStreamer 日志桥接（需在 gst_init 后调用）
/// @return 初始化是否成功
MSF_API bool MsfLoggerInit(const LogConfig& config = LogConfig{}, 
                           bool install_gst_bridge = true);

/// 关闭 MSF Logger 系统
MSF_API void MsfLoggerShutdown();

} // namespace log
} // namespace msf

// 实现
bool MsfLoggerInit(const LogConfig& config, bool install_gst_bridge) {
    if (!MsfLogger::GetInstance().Initialize(config)) {
        return false;
    }
    
    if (install_gst_bridge) {
        GstLogBridge::Install();
    }
    
    return true;
}

void MsfLoggerShutdown() {
    GstLogBridge::Uninstall();
    MsfLogger::GetInstance().Shutdown();
}
```

### 7.5 使用场景

#### 场景 1：使用 gst-launch 命令行工具

用户使用 `gst-launch-1.0` 运行 pipeline，无法调用初始化函数。此时：
- MsfLogger 在首次使用时自动以默认配置初始化（仅控制台输出）
- GstLogBridge 未安装，GStreamer 日志使用原生输出
- MSF 内部日志通过 `MSF_XXX` 宏输出到控制台

```bash
# GStreamer 日志通过 GST_DEBUG 环境变量控制
# MSF 日志通过 MSF_LOG_LEVEL 环境变量控制（可选支持）
GST_DEBUG=3 MSF_LOG_LEVEL=DEBUG gst-launch-1.0 imgscansrc location=./images ! ...
```

#### 场景 2：自定义 GStreamer 应用

用户编写自己的 GStreamer 应用，可完全控制初始化：

```cpp
#include <gst/gst.h>
#include "msf_logger.hpp"

int main(int argc, char* argv[]) {
    // 1. 初始化 GStreamer
    gst_init(&argc, &argv);
    
    // 2. 初始化 MSF Logger（可选，但推荐）
    msf::log::LogConfig config;
    config.console_enabled = true;
    config.file_enabled = true;
    config.file_path = "/var/log/msf/app.log";
    
    msf::log::MsfLoggerInit(config, true);  // 同时安装 GstLogBridge
    
    MSF_INFO("Application started");
    
    // 3. 创建 pipeline
    GstElement* pipeline = gst_parse_launch("imgscansrc ! ...", nullptr);
    
    // ... 运行 pipeline ...
    
    // 4. 清理
    gst_object_unref(pipeline);
    msf::log::MsfLoggerShutdown();
    gst_deinit();
    
    return 0;
}
```

### 7.6 环境变量支持

为了在无法调用初始化函数的场景下（如 gst-launch）提供配置能力，MsfLogger 支持以下环境变量：

| 环境变量 | 说明 | 默认值 |
|----------|------|--------|
| `MSF_LOG_LEVEL` | 全局日志等级（TRACE/DEBUG/INFO/WARNING/ERROR/FATAL/OFF） | INFO |
| `MSF_LOG_FILE` | 日志文件路径，设置后启用文件输出 | 无 |
| `MSF_LOG_PATTERN` | 日志格式 pattern | 默认 pattern |
| `MSF_GST_BRIDGE` | 是否自动安装 GstLogBridge（1/0） | 0 |

```cpp
// 在 InitializeDefault() 中读取环境变量
void MsfLogger::InitializeDefault() {
    LogConfig config;
    
    // 读取环境变量
    if (const char* level = std::getenv("MSF_LOG_LEVEL")) {
        config.default_level = ParseLogLevel(level);
    }
    
    if (const char* file = std::getenv("MSF_LOG_FILE")) {
        config.file_enabled = true;
        config.file_path = file;
    }
    
    if (const char* pattern = std::getenv("MSF_LOG_PATTERN")) {
        config.pattern = pattern;
    }
    
    InitializeInternal(config);
    
    // 自动安装 GstLogBridge（仅当环境变量启用）
    if (const char* bridge = std::getenv("MSF_GST_BRIDGE")) {
        if (std::string(bridge) == "1") {
            GstLogBridge::Install();
        }
    }
}
```

### 7.7 初始化流程图

```plantuml
@startuml Logger_Init_Flowchart
!theme aws-orange

start

:首次调用 MSF_XXX 宏\n或 MsfLogger::GetInstance();

if (Logger 已初始化?) then (是)
    :直接返回单例;
else (否)
    :创建 MsfLogger 实例;
    :读取环境变量;
    :应用默认配置;
    :创建 spdlog async_logger;
    :添加 console sink;
    
    if (MSF_LOG_FILE 设置?) then (是)
        :添加 file sink;
    endif
    
    if (MSF_GST_BRIDGE=1?) then (是)
        :安装 GstLogBridge;
    endif
    
    :标记已初始化;
endif

:返回 Logger 单例;

stop

@enduml
```

## 8. 自动初始化实现

为了确保 Logger 系统在无需手动调用的情况下也能正常工作（支持 gst-launch 等场景），MSF 实现了**库构造函数自动初始化**机制。

### 8.1 实现文件

`source/public/logger/logger_auto_init.cpp` 包含：
- `__attribute__((constructor))` 标记的构造函数 - 在 msfpublic.so 加载时自动执行
- `__attribute__((destructor))` 标记的析构函数 - 在 msfpublic.so 卸载时自动执行

### 8.2 初始化流程

```plantuml
@startuml Auto_Init_Flow
!theme aws-orange

start

:加载 msfpublic.so;

:__attribute__((constructor))\nMsfLoggerAutoInit();

:读取环境变量配置;

:初始化 MsfLogger;

if (GStreamer 已初始化?) then (是)
    :直接安装 GstLogBridge;
else (否)
    :延迟安装\n(在 plugin_init 中);
endif

:输出初始化日志;

:继续加载其他模块;

note right
    插件加载时会再次检查
    如果 GstLogBridge 未安装
    则在 plugin_init 中安装
end note

stop

@enduml
```

### 8.3 多重保障机制

为了确保 GstLogBridge 被正确安装，实现了三层保障：

1. **库构造函数（首选）**：`logger_auto_init.cpp` 在库加载时尝试安装
2. **插件初始化（备用）**：各插件的 `plugin_init` 再次检查并安装
3. **运行时安装（可选）**：应用层可随时调用 `GstLogBridge::Install()`

这确保了无论在何种场景下（gst-launch、自定义应用、单元测试），Logger 系统都能正常工作。

### 8.4 禁用自动初始化

如果需要禁用自动初始化（例如在特殊测试场景），可设置环境变量：

```bash
export MSF_GST_BRIDGE=0  # 禁用 GStreamer 日志桥接
```

## 9. 注意事项

1. **线程安全**：MsfLogger 和 LogCategoryRegistry 内部使用互斥锁保证线程安全，单例初始化使用 C++11 magic static
2. **性能考虑**：日志宏内置等级检查，避免不必要的字符串格式化开销
3. **GStreamer 兼容**：GstLogBridge 安装后，原有的 `GST_DEBUG` 等宏仍可正常使用，日志会被重定向到 MSF Logger
4. **热更新配置**：可在运行时调用 `Initialize()` 重新配置日志系统（如动态调整日志等级、添加/移除 sink）
5. **资源清理**：长期运行的应用应在退出前调用 `MsfLoggerShutdown()` 确保日志刷新完成
6. **自动初始化**：无需手动调用初始化函数，库加载时会自动初始化。支持通过环境变量配置
