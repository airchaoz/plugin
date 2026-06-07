# 配置参考：错误码与日志约定

> 源文档：`docs/MODULE-DESIGN.md` §9
> 本文件为运维配置参考，不含设计理由。

---

## 错误码枚举

**文件：** `include/common/ErrorCode.h`

```cpp
enum class ErrorCode : int {
    // 通用 (0-99)
    SUCCESS          = 0,
    UNKNOWN          = 1,
    NOT_IMPLEMENTED  = 2,

    // 配置 (100-199)
    CONFIG_NOT_FOUND       = 100,
    CONFIG_PARSE_ERROR     = 101,
    CONFIG_INVALID_FILTER  = 102,
    CONFIG_CYCLE_DETECTED  = 103,

    // 进程管理 (200-299)
    PROCESS_LAUNCH_FAILED    = 200,
    PROCESS_CRASHED          = 201,
    PROCESS_TIMEOUT          = 202,
    PROCESS_CONNECT_FAILED   = 203,
    PROCESS_RESTART_EXCEEDED = 204,

    // 插件加载 (300-399)
    PLUGIN_LOAD_FAILED       = 300,
    PLUGIN_VERSION_MISMATCH  = 301,
    PLUGIN_SYMBOL_NOT_FOUND  = 302,
    PLUGIN_CREATE_FAILED     = 303,
    PLUGIN_INIT_FAILED       = 304,

    // IPC (400-499)
    SHM_CREATE_FAILED    = 400,
    SHM_OPEN_FAILED      = 401,
    SHM_WRITE_OVERFLOW   = 402,
    SOCKET_CONNECT_FAILED= 403,
    SOCKET_BIND_FAILED   = 404,
    MESSAGE_SEND_FAILED  = 405,
    MESSAGE_RECV_FAILED  = 406,
};
```

### 错误码分类

| 范围 | 类别 | 说明 |
|------|------|------|
| 0–99 | 通用 | 基础错误，非特定模块 |
| 100–199 | 配置 | 配置文件相关错误 |
| 200–299 | 进程管理 | 子进程生命周期相关错误 |
| 300–399 | 插件加载 | 插件 `.so` 加载和初始化相关错误 |
| 400–499 | IPC | 共享内存和 UDS 通讯相关错误 |

---

## 日志约定

### 日志宏

**文件：** `include/common/Logger.h`

```cpp
#include <Poco/Logger.h>
#include <Poco/Message.h>

#define LOG_DEBUG(msg)   Poco::Logger::get("PluginPipeline").debug(msg)
#define LOG_INFO(msg)    Poco::Logger::get("PluginPipeline").information(msg)
#define LOG_WARN(msg)    Poco::Logger::get("PluginPipeline").warning(msg)
#define LOG_ERROR(msg)   Poco::Logger::get("PluginPipeline").error(msg)

// 带前缀的日志 (标识是哪个 filter)
#define FILTER_LOG_INFO(name, msg) \
    LOG_INFO("[filter:" << (name) << "] " << (msg))
```

### 日志级别

| 级别 | 宏 | 使用场景 |
|------|-----|---------|
| DEBUG | `LOG_DEBUG` | 开发调试，默认关闭 |
| INFO | `LOG_INFO` | 常规运行信息（进程启动、初始化完成） |
| WARNING | `LOG_WARN` | 非致命异常（子进程重启、超时后重试） |
| ERROR | `LOG_ERROR` | 致命错误（配置加载失败、插件崩溃） |

### 日志格式

```
[YYYY-MM-DD HH:MM:SS.mmm] [级别] [模块] 消息内容
```

### 字段说明

| 字段 | 格式 | 示例 |
|------|------|------|
| 时间戳 | `YYYY-MM-DD HH:MM:SS.mmm` | `2026-06-07 10:00:00.123` |
| 级别 | 单字母缩写 | `D` / `I` / `W` / `E` |
| 模块 | 字符串标识 | `host` / `plugin:decoder` |
| 消息 | 自由文本 | `PipelineContext initialized, 4 filters loaded` |

### 日志示例

```
[2026-06-07 10:00:00.123] [I] [host] PipelineContext initialized, 4 filters loaded
[2026-06-07 10:00:00.234] [I] [host] launch decoder (PID=1234)
[2026-06-07 10:00:00.235] [I] [plugin:decoder] PluginLoader loaded libdecoder.so v1.0
[2026-06-07 10:00:05.456] [E] [host] normalize process crashed (signal 11), restarting...
```

---

## 附录：关键数据结构内存布局

| 结构 | 大小 | 位置 |
|------|------|------|
| `ShmHeader` | 256 bytes | SHM 区域起始 |
| SHM Data In | 8 MB | SHM 区域 + 256 |
| SHM Data Out | 8 MB | SHM 区域 + 256 + 8MB |
| `Message` 编码 | 9 + payload_len bytes | UDS 流 |
| `Context` 序列化 | 动态 | SHM Data In / Out 区域 |
| `PluginVersion` | 8 bytes | `.so` 只读数据段 |

---

## 层间引用

| 引用 | 说明 |
|------|------|
| 见 [MODULE-common.md](../../2-design/modules/MODULE-common.md) | Common 模块接口定义 |
| 见 [IPC.md](../../2-design/data/protocol/IPC.md) | SHM 布局协议 |
| 见 [MESSAGE.md](../../2-design/data/protocol/MESSAGE.md) | 消息协议 |
