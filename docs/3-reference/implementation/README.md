# 实现参考 (Implementation Reference)

> 本文档不再内嵌源码副本。遵循 DRY 原则，所有实现代码均在项目源码目录中。
> 下方列出设计层文档引用的代码文件与项目源码的对应关系。

## 头文件

| 引用路径 | 实际路径 |
|---------|---------|
| `common/ErrorCode.h` | [`include/common/ErrorCode.h`](../../../include/common/ErrorCode.h) |
| `common/Context.h` | [`include/common/Context.h`](../../../include/common/Context.h) |
| `common/Message.h` | [`include/common/Message.h`](../../../include/common/Message.h) |
| `common/ShmChannel.h` | [`include/common/ShmChannel.h`](../../../include/common/ShmChannel.h) |
| `host/PluginProcessManager.h` | [`include/host/PluginProcessManager.h`](../../../include/host/PluginProcessManager.h) |
| `host/ShmProxy.h` | [`include/host/ShmProxy.h`](../../../include/host/ShmProxy.h) |
| `host/GraphBuilder.h` | [`include/host/GraphBuilder.h`](../../../include/host/GraphBuilder.h) |
| `host/PipelineContext.h` | [`include/host/PipelineContext.h`](../../../include/host/PipelineContext.h) |
| `plugin/FilterPlugin.h` | [`include/plugin/FilterPlugin.h`](../../../include/plugin/FilterPlugin.h) |
| `plugin/PluginVersion.h` | [`include/plugin/PluginVersion.h`](../../../include/plugin/PluginVersion.h) |
| `plugin/PluginState.h` | [`include/plugin/PluginState.h`](../../../include/plugin/PluginState.h) |
| `plugin/PluginFactory.h` | [`include/plugin/PluginFactory.h`](../../../include/plugin/PluginFactory.h) |
| `plugin_runtime/PluginRuntime.h` | [`include/plugin_runtime/PluginRuntime.h`](../../../include/plugin_runtime/PluginRuntime.h) |
| `plugin_runtime/PluginLoader.h` | [`include/plugin_runtime/PluginLoader.h`](../../../include/plugin_runtime/PluginLoader.h) |

## 源文件

| 引用路径 | 实际路径 |
|---------|---------|
| `common/Context.cpp` | [`src/common/Context.cpp`](../../../src/common/Context.cpp) |
| `common/Message.cpp` | [`src/common/Message.cpp`](../../../src/common/Message.cpp) |
| `common/ShmChannel.cpp` | [`src/common/ShmChannel.cpp`](../../../src/common/ShmChannel.cpp) |
| `host/PluginProcessManager.cpp` | [`src/host/PluginProcessManager.cpp`](../../../src/host/PluginProcessManager.cpp) |
| `host/ShmProxy.cpp` | [`src/host/ShmProxy.cpp`](../../../src/host/ShmProxy.cpp) |
| `host/GraphBuilder.cpp` | [`src/host/GraphBuilder.cpp`](../../../src/host/GraphBuilder.cpp) |
| `host/PipelineContext.cpp` | [`src/host/PipelineContext.cpp`](../../../src/host/PipelineContext.cpp) |
| `host/main.cpp` | [`src/host/main.cpp`](../../../src/host/main.cpp) |
| `plugin_runtime/PluginRuntime.cpp` | [`src/plugin_runtime/PluginRuntime.cpp`](../../../src/plugin_runtime/PluginRuntime.cpp) |
| `plugin_runtime/PluginLoader.cpp` | [`src/plugin_runtime/PluginLoader.cpp`](../../../src/plugin_runtime/PluginLoader.cpp) |
| `plugin_runtime/main.cpp` | [`src/plugin_runtime/main.cpp`](../../../src/plugin_runtime/main.cpp) |

## 测试文件

| 引用路径 | 实际路径 |
|---------|---------|
| `test_context.cpp` | [`tests/test_context.cpp`](../../../tests/test_context.cpp) |
| `test_message.cpp` | [`tests/test_message.cpp`](../../../tests/test_message.cpp) |
| `test_plugin_version.cpp` | [`tests/test_plugin_version.cpp`](../../../tests/test_plugin_version.cpp) |
| `test_shm_channel.cpp` | [`tests/test_shm_channel.cpp`](../../../tests/test_shm_channel.cpp) |
| `test_pipeline_integration.cpp` | [`tests/test_pipeline_integration.cpp`](../../../tests/test_pipeline_integration.cpp) |
