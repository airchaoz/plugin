# Common 模块设计

> 源文档：`docs/MODULE-DESIGN.md` §2
> 完整实现见 `src/common/`

---

## 2.1 Context — 数据上下文

**文件：** `include/common/Context.h`

**职责：** 在 Taskflow 节点（ShmProxy）间传递的数据载体。可序列化/反序列化到 SharedMemory。

```cpp
// include/common/Context.h
#pragma once
#include <string>
#include <vector>
#include <memory>
#include <any>
#include <map>
#include <stdexcept>

class Context {
public:
    Context() = default;

    // 写操作
    void set(const std::string& key, const std::vector<char>& data);
    void set(const std::string& key, const std::string& data);

    // 读操作
    bool has(const std::string& key) const;
    std::vector<char> getBlob(const std::string& key) const;
    std::string getString(const std::string& key) const;

    // 枚举
    std::vector<std::string> keys() const;

    // 错误记录 (节点处理失败时写入)
    void setError(const std::string& node, const std::string& message);
    bool hasError(const std::string& node) const;
    std::string getError(const std::string& node) const;

    // 序列化 <-> std::vector<char> (用于 SHM 传输)
    std::vector<char> serialize() const;
    static Context deserialize(const std::vector<char>& data);

private:
    // 用 vector<char> 统一存储，避免 std::any 的序列化难题
    std::map<std::string, std::vector<char>> data_;
    std::map<std::string, std::string> errors_;
    // 遍历追踪 (记录经过的 filter 链)
    std::vector<std::string> trace_;
};
```

**序列化格式（内部）：**

```
[4 bytes] key_count
    [4 bytes] key_len   [key_len bytes] key
    [4 bytes] val_len   [val_len bytes] value
    ... (repeat for each key)
[4 bytes] error_count
    [4 bytes] node_len  [node_len bytes] node
    [4 bytes] msg_len   [msg_len bytes] message
    ... (repeat for each error)
```

**线程安全性：** 非线程安全。每个 Taskflow 节点串行访问。如需并发读写同一 Context，由调用方加锁。

---

## 2.2 ShmChannel — 共享内存通道

**文件：** `include/common/ShmChannel.h`

**职责：** 封装 `Poco::SharedMemory`，提供固定布局的读/写操作。Host 和 Plugin 进程各持一端。

### 数据结构定义

```cpp
// SharedMemory 头部
struct ShmHeader {
    uint32_t magic;           // 0x504C5547 ("PLUG")
    uint32_t version;         // 布局版本 (当前 = 1)
    uint64_t data_in_offset;  // 输入区起始偏移
    uint64_t data_in_size;    // 输入数据有效字节数
    uint64_t data_out_offset; // 输出区起始偏移
    uint64_t data_out_size;   // 输出数据有效字节数
    char     reserved[224];   // 填充到 256 字节
};
static_assert(sizeof(ShmHeader) == 256);

// 共享内存总大小 = header + data_in + data_out
struct ShmLayout {
    static constexpr size_t HEADER_SIZE  = 256;
    static constexpr size_t DATA_SIZE    = 8 * 1024 * 1024; // 8MB
    static constexpr size_t TOTAL_SIZE   = HEADER_SIZE + 2 * DATA_SIZE;

    static size_t dataInOffset()  { return HEADER_SIZE; }
    static size_t dataInSize()    { return DATA_SIZE; }
    static size_t dataOutOffset() { return HEADER_SIZE + DATA_SIZE; }
    static size_t dataOutSize()   { return DATA_SIZE; }
};
```

### 类声明

```cpp
class ShmChannel {
public:
    // 创建端 (Host): 创建或打开已存在的 SHM 区域
    // name = "decoder" → /plugin_decoder_shm
    explicit ShmChannel(const std::string& filterName, bool create);

    ~ShmChannel();

    // 写入输入区
    void writeInput(const std::vector<char>& data);

    // 从输出区读取
    std::vector<char> readOutput() const;

    // 查询状态
    bool isValid() const;
    std::string name() const;

private:
    std::string shmName_;           // /plugin_{name}_shm
    std::unique_ptr<Poco::SharedMemory> shm_;
    ShmHeader* header_ = nullptr;
    char* dataIn_ = nullptr;
    char* dataOut_ = nullptr;
};
```

### 关键算法（伪代码）

```
writeInput(data):
  1. if data.size() > ShmLayout::DATA_SIZE → 截断/报错
  2. memcpy(dataIn_, data.data(), data.size())
  3. header_->data_in_size = data.size()

readOutput():
  1. 检查 header_->data_out_size
  2. 返回 vector<char>(dataOut_, dataOut_ + data_out_size)
```

**线程安全性：** 非线程安全。Host 端的 ShmProxy 在 Taskflow 中串行调用。

---

## 2.3 Message — 消息协议

**文件：** `include/common/Message.h`

**职责：** 定义 UDS 消息格式和序列化。

### 数据结构定义

```cpp
// 消息类型
enum class MessageType : uint8_t {
    INIT     = 0,  // Host → Plugin: 初始化配置
    EXEC     = 1,  // Host → Plugin: 执行 filter
    DONE     = 2,  // Plugin → Host: 执行成功
    ERROR    = 3,  // Plugin → Host: 执行异常
    SHUTDOWN = 4,  // Host → Plugin: 优雅终止
};

struct Message {
    MessageType type;
    uint32_t    seq;         // 序列号
    std::string payload;     // JSON 字符串 (可选)
};
```

序列化格式: `[type:1][seq:4][payload_len:4][payload:payload_len]` (定长头部 + 变长负载)

### 类声明

```cpp
class MessageCodec {
public:
    static std::vector<char> encode(const Message& msg);
    static Message decode(const std::vector<char>& data);
};

// 读写封装 (带长度前缀)
class MessageStream {
public:
    explicit MessageStream(Poco::Net::StreamSocket& socket);

    void send(const Message& msg);
    bool tryReceive(Message& msg, int timeoutMs);  // 超时返回 false
    Message receive();                              // 阻塞

private:
    Poco::Net::StreamSocket& socket_;
};
```

### 消息二进制格式

```
 0                   1                   2                   3
 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
┌─────────────────────────────────────────────────────────────────┐
│  type (1B)    │          seq (4B, big-endian)                   │
├─────────────────────────────────────────────────────────────────┤
│                   payload_len (4B, big-endian)                  │
├─────────────────────────────────────────────────────────────────┤
│                                                                 │
│                    payload (payload_len bytes)                   │
│                                                                 │
└─────────────────────────────────────────────────────────────────┘
```

---

## 层间引用

| 引用 | 说明 |
|------|------|
| 见 [MODULE-MAP.md](MODULE-MAP.md) | 模块依赖关系与流程时序 |
| 协议详述见 [IPC.md](../data/protocol/IPC.md) | SHM 布局协议 |
| 协议详述见 [MESSAGE.md](../data/protocol/MESSAGE.md) | 消息二进制协议 |
