# IPC 协议：消息格式设计

> 源文档：`docs/MODULE-DESIGN.md` §2.3
> 类签名见 [MODULE-common.md](../../modules/MODULE-common.md) §2.3

---

## 消息类型

```cpp
enum class MessageType : uint8_t {
    INIT     = 0,  // Host → Plugin: 初始化配置
    EXEC     = 1,  // Host → Plugin: 执行 filter
    DONE     = 2,  // Plugin → Host: 执行成功
    ERROR    = 3,  // Plugin → Host: 执行异常
    SHUTDOWN = 4,  // Host → Plugin: 优雅终止
};
```

### 消息交互序列

```mermaid
sequenceDiagram
    participant H as Host
    participant P as Plugin

    Note over H: PluginProcessManager::startAll()
    H->>P: INIT (seq=1, payload=config JSON)
    P->>P: plugin_->initialize(config)
    P-->>H: DONE (seq=1)

    Note over H: ShmProxy::process()
    H->>H: shm.writeInput(serializedCtx)
    H->>P: EXEC (seq=N)
    P->>P: shm.readInput() → plugin_->process(ctx) → shm.writeOutput()
    P-->>H: DONE (seq=N)
    H->>H: shm.readOutput() → mergeContext()

    Note over H: PipelineContext::shutdown()
    H->>P: SHUTDOWN
    P->>P: exit(0)
```

---

## Message 结构

```cpp
struct Message {
    MessageType type;
    uint32_t    seq;         // 序列号
    std::string payload;     // JSON 字符串 (可选)
};
```

---

## 二进制编码格式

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

| 字段 | 大小 | 字节序 | 说明 |
|------|------|--------|------|
| type | 1 byte | — | MessageType 枚举值 |
| seq | 4 bytes | big-endian | 消息序列号 |
| payload_len | 4 bytes | big-endian | 负载长度（0 表示无负载） |
| payload | payload_len bytes | — | JSON 格式负载数据 |

### 编码规则

```
encode(msg):
  1. 分配 9 + msg.payload.size() 字节 buffer
  2. 写入 type（1B）
  3. 写入 seq（4B, big-endian）
  4. 写入 payload_len（4B, big-endian）
  5. 写入 payload 原始字节
  6. 返回 buffer

decode(data):
  1. 读取 type（从 data[0]）
  2. 读取 seq（从 data[1..4], big-endian）
  3. 读取 payload_len（从 data[5..8], big-endian）
  4. 读取 payload（data[9..9+payload_len)）
  5. 返回 Message{type, seq, payload}
```

---

## MessageStream 协议

基于 `Poco::Net::StreamSocket` 的流式读写封装。

### send 协议

```
send(msg):
  1. 调用 MessageCodec::encode(msg) 得到二进制数据
  2. 先发送 4 字节的帧长度 (big-endian, 含自身)
  3. 再发送二进制数据
```

### receive 协议

```receive():
  1. 读取 4 字节帧长度 (big-endian)
  2. 读取对应长度的数据
  3. 调用 MessageCodec::decode() 还原 Message
```

### tryReceive 协议

```
tryReceive(msg, timeoutMs):
  1. 设置 socket 超时 = timeoutMs
  2. 尝试 receive 帧长度
  3. 若超时: 返回 false
  4. 继续 receive 帧数据并 decode
  5. 返回 true
```

---

## 消息大小约束

| 约束 | 值 | 说明 |
|------|-----|------|
| 最大 payload 长度 | 不受限制（受 UDS buffer 限制） | 大数据建议通过 SHM 传输 |
| 典型 INIT payload | < 4KB | JSON 配置字符串 |
| 典型 EXEC/ERROR payload | < 1KB | 错误信息或状态描述 |

---

## 层间引用

| 引用 | 说明 |
|------|------|
| 见 [MODULE-common.md](../../modules/MODULE-common.md) §2.3 | Message, MessageCodec, MessageStream 类声明 |
| 见 [IPC.md](IPC.md) | SHM 布局协议 |
| 完整实现见 [Message.cpp](../../../3-reference/implementation/src/common/Message.cpp) | 编码/解码具体实现 |
