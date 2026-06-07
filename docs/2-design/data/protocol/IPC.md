# IPC 协议：共享内存布局设计

> 源文档：`docs/MODULE-DESIGN.md` §2.2, 附录
> 类签名见 [MODULE-common.md](../../modules/MODULE-common.md) §2.2

---

## SHM 区域布局

```mermaid
graph LR
    subgraph SHM["共享内存 (16MB + 256B)"]
        HDR["ShmHeader (256B)<br/>magic / version / offsets / sizes"]
        DI["Data In (8MB)<br/>Host → Plugin"]
        DO["Data Out (8MB)<br/>Plugin → Host"]
    end
    HDR --> DI
    DI --> DO
```

| 区域 | 偏移 | 大小 |
|------|------|------|
| ShmHeader | 0 | 256 bytes |
| Data In | 256 | 8 MB |
| Data Out | 256 + 8 MB | 8 MB |

**总大小**: 256 + 8MB + 8MB = 16MB + 256 bytes

---

## ShmHeader — 共享内存头部

```cpp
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
```

### 字段说明

| 字段 | 类型 | 说明 |
|------|------|------|
| `magic` | uint32_t | 魔数 `0x504C5547` ("PLUG")，用于验证 SHM 区域有效性 |
| `version` | uint32_t | 布局版本号，当前为 1 |
| `data_in_offset` | uint64_t | Data In 区域相对于 SHM 起始的偏移量（= 256） |
| `data_in_size` | uint64_t | Data In 中实际有效数据字节数（由写入方设置） |
| `data_out_offset` | uint64_t | Data Out 区域相对于 SHM 起始的偏移量（= 256 + 8MB） |
| `data_out_size` | uint64_t | Data Out 中实际有效数据字节数（由写入方设置） |
| `reserved` | char[224] | 填充保留，确保 ShmHeader 为 256 字节 |

---

## ShmLayout — 布局常量

```cpp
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

---

## 读写协议

### Host 写入 (writeInput)

```
1. 检查 data.size() ≤ ShmLayout::DATA_SIZE
   若超出: 截断或返回错误
2. memcpy(ShmLayout::dataInOffset(), data.data(), data.size())
3. header->data_in_size = data.size()
```

### Host 读取 (readOutput)

```
1. 读取 header->data_out_size
2. 返回 vector<char>(dataOutOffset(), dataOutOffset() + data_out_size)
```

### Plugin 读取输入 (deserializeInput)

```
1. 读取 header->data_in_size
2. 反序列化 dataIn 区域到 Context
```

### Plugin 写入输出 (serializeOutput)

```
1. 序列化 Context 到 vector<char>
2. 检查大小 ≤ ShmLayout::DATA_SIZE
3. memcpy(ShmLayout::dataOutOffset(), data.data(), data.size())
4. header->data_out_size = data.size()
```

---

## SHM 生命周期

| 阶段 | Host 端操作 | Plugin 端操作 |
|------|------------|--------------|
| 创建 | `ShmChannel(name, create=true)` 创建 SHM | — |
| 连接 | — | `ShmChannel(name, create=false)` 打开已有 SHM |
| 运行 | writeInput / readOutput | 读取 Data In / 写入 Data Out |
| 销毁 | 进程退出时 OS 自动清理 | 进程退出时自动断开 |

---

## 层间引用

| 引用 | 说明 |
|------|------|
| 见 [MODULE-common.md](../../modules/MODULE-common.md) §2.2 | ShmChannel 类声明 |
| 见 [MESSAGE.md](MESSAGE.md) | UDS 消息协议 |
| 完整实现见 [ShmChannel.cpp](../../../3-reference/implementation/src/common/ShmChannel.cpp) | SHM 读写实际操作 |
