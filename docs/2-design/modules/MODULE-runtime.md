# Plugin Runtime 模块设计

> 源文档：`docs/MODULE-DESIGN.md` §4
> 完整实现见 [src/plugin_runtime/](../../3-reference/implementation/src/plugin_runtime/)

---

## 4.1 PluginRuntime — 插件进程主循环

**文件：** `include/plugin_runtime/PluginRuntime.h`

**职责：** 每个 filter 子进程的入口主循环。加载 `.so` → 等待消息 → 读写 SHM → 调用 filter → 回复。

### 数据结构定义

```cpp
struct RuntimeConfig {
    std::string filterName;     // --name
    std::string libPath;        // --lib
    std::string initConfig;     // --config (JSON)
};
```

### 类声明

```cpp
class PluginRuntime {
public:
    explicit PluginRuntime(const RuntimeConfig& config);
    ~PluginRuntime();

    // 启动 (阻塞直到 shutdown)
    void run();

    // 请求停止
    void stop();

private:
    RuntimeConfig config_;
    std::unique_ptr<ShmChannel> shm_;
    std::unique_ptr<PluginLoader> loader_;
    FilterPlugin* plugin_ = nullptr;

    Poco::Net::LocalServerSocket serverSocket_;
    std::unique_ptr<Poco::Net::LocalSocket> clientSocket_;
    std::atomic<bool> running_{true};

    uint32_t seq_ = 0;

    // 设置 SHM + Socket 监听
    bool setupIpc();

    // 处理一次消息
    void handleMessage(const Message& msg);

    // plugin 调用封装 (含异常隔离)
    void executePlugin();

    // Context 序列化/反序列化
    Context deserializeInput();
    void serializeOutput(const Context& ctx);
};
```

---

## 4.2 关键流程：`run()`（伪代码）

```
run():
  1. 创建 SHM 通道 (create=false, 作为 SHM 连接方)
     shm_ = new ShmChannel(config_.filterName, false)

  2. 创建 LocalServerSocket, 监听 /tmp/plugin_{name}.sock

  3. 等待 Host 连接
     clientSocket_ = serverSocket_.acceptConnection()
     MessageStream ms(*clientSocket_)

  4. 加载插件 .so
     loader_ = new PluginLoader()
     plugin_ = loader_->load(config_.libPath)
     如果加载失败, 发送 error 并退出

  5. 等待 Host 的 init 指令
     initMsg = ms.receive()
     if initMsg.type == INIT:
       plugin_->initialize(initMsg.payload)
       ms.send({DONE, initMsg.seq, ""})

  6. 主消息循环
     while running_:
       msg = tryReceive(超时 1000ms)
       switch msg.type:
         EXEC:     executePlugin(), ms.send({DONE, msg.seq, ""})
         SHUTDOWN: running_ = false
         default:  忽略

  7. 清理
     plugin_->finalize()
     loader_->unload()
```

---

## 4.3 PluginLoader — 单插件加载器

**文件：** `include/plugin_runtime/PluginLoader.h`

**职责：** 封装 POCO `ClassLoader`，加载单个 `.so`，校验版本。

### 数据结构定义

```cpp
struct LoadResult {
    bool success = false;
    std::string error;
    FilterPlugin* instance = nullptr;
    PluginVersion version{0, 0};
    std::string name;
};
```

### 类声明

```cpp
class PluginLoader {
public:
    PluginLoader();
    ~PluginLoader();

    // 加载 .so 并创建插件实例
    // 包含: 加载 → 读版本 → 校验 → 创建
    // 失败时返回 LoadResult{success=false, error="..."}
    LoadResult load(const std::string& libPath);

    // 卸载
    void unload();

    // 查询已加载的插件信息
    const LoadResult& result() const { return result_; }

private:
    Poco::ClassLoader<FilterPlugin> loader_;
    LoadResult result_;

    // 读取 extern "C" 符号
    PluginVersion readVersion(const std::string& libPath);
    std::string readName(const std::string& libPath);
};
```

### 关键算法：`load()`（伪代码）

```
load(libPath):
  1. POCO ClassLoader 加载 .so
     若抛异常: 返回 {success=false, error="loadLibrary failed: ..."}

  2. 读取 PLUGIN_API_VERSION 符号
     若 version.major == 0 && version.minor == 0:
       卸载, 返回 {success=false, error="version symbol not found"}

  3. 读取 PLUGIN_NAME 符号
     若 name 为空: 卸载, 返回 {success=false, error="name symbol not found"}

  4. 版本校验 (与运行时约定版本比对, 例如 HOST_VERSION = {1, 0})
     若 !compatible(HOST_VERSION, ver):
       卸载, 返回 {success=false, error="version mismatch: ..."}

  5. 创建实例
     若抛异常: 卸载, 返回 {success=false, error="create failed: ..."}

  6. 记录并返回 LoadResult{success=true, instance, ver, name}
```

---

## 4.4 Plugin Runtime 主流程

**文件：** `src/plugin_runtime/main.cpp`

**职责：** 子进程入口。解析 CLI 参数，启动 PluginRuntime。

简要流程：
1. 解析命令行参数 `--name`（filter 名称）、`--lib`（插件 .so 路径）、`--config`（JSON 初始化配置）
2. 校验参数完整性（name 和 lib 不可为空）
3. 创建 `PluginRuntime` 实例并调用 `run()`

> 完整实现见 [main.cpp](../../3-reference/implementation/src/plugin_runtime/main.cpp)

---

## 层间引用

| 引用 | 说明 |
|------|------|
| 见 [MODULE-MAP.md](MODULE-MAP.md) | 模块依赖关系与流程时序 |
| 见 [MODULE-common.md](MODULE-common.md) | Common 模块（Context, ShmChannel, Message） |
| 见 [MODULE-plugin.md](MODULE-plugin.md) | Plugin 接口（FilterPlugin, PluginVersion） |
