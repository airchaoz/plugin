# Phase Planning

> Extracted from `IMPLEMENTATION-PLAN.md`. All source code has been moved to [3-reference](../../3-reference/implementation/src/).

---

## Phase Dependency Diagram

```
Phase 0: Build System & Project Skeleton
     │
     ▼
Phase 1: Common Module (Context, Message, ErrorCode)
     │
     ▼
Phase 2: Plugin Interface (FilterPlugin, Version, State, Factory)
     │
     ▼
Phase 3: Shared Memory (ShmChannel, MessageStream)
     │
     ▼
Phase 4: Plugin Runtime (PluginLoader, PluginRuntime, plugin_process)
     │
     ▼
Phase 5: Host Module (PluginProcessManager, ShmProxy, GraphBuilder, PipelineContext, host)
     │
     ▼
Phase 6: Example Plugins (decoder, normalize, analyze, encoder)
     │
     ▼
Phase 7: Integration Test & Demo
```

---

## Phase 0: Build System & Project Skeleton

**Goal:** 搭建项目骨架和构建系统，确保 cmake configure + 空项目编译通过。

**Files:**
- Create: `CMakeLists.txt`
- Create: `conanfile.txt`
- Create: `src/host/CMakeLists.txt`
- Create: `src/plugin_runtime/CMakeLists.txt`
- Create: `src/host/main.cpp` (empty main)
- Create: `src/plugin_runtime/main.cpp` (empty main)
- Create: `src/common/CMakeLists.txt`
- Create: `include/common/dummy.h` (placeholder)
- Create: `config/pipeline.json`
- Create: `.gitignore`

### Task 0.1: Create Directory Structure and .gitignore

- [ ] **Create directory structure**
  ```bash
  mkdir -p include/common include/plugin include/host include/plugin_runtime
  mkdir -p src/common src/host src/plugin_runtime
  mkdir -p plugins/decoder plugins/normalize plugins/analyze plugins/encoder
  mkdir -p tests
  mkdir -p config
  ```

- [ ] **Create `.gitignore`**
  ```gitignore
  # Build directories
  build/
  cmake-build-*/
  out/

  # IDE
  .vscode/
  .idea/
  *.swp
  *.swo
  *~

  # OS
  .DS_Store
  Thumbs.db

  # Conan
  conaninfo.txt
  conanbuildinfo.*
  conanbuild.*
  conanenv.*
  ```

- [ ] **Create `config/pipeline.json`**
  ```json
  {
    "filters": [
      {"name": "decoder",   "lib": "plugins/libdecoder.so",   "config": {"type": "base64"}},
      {"name": "normalize", "lib": "plugins/libnormalize.so", "config": {"scale": 1.0}},
      {"name": "analyze",   "lib": "plugins/libanalyze.so",   "config": {}},
      {"name": "encoder",   "lib": "plugins/libencoder.so",   "config": {"format": "json"}}
    ],
    "edges": [
      {"from": "decoder",   "to": "normalize"},
      {"from": "decoder",   "to": "analyze"},
      {"from": "normalize", "to": "encoder"},
      {"from": "analyze",   "to": "encoder"}
    ],
    "numThreads": 4
  }
  ```

- [ ] **Create `include/common/dummy.h`** — placeholder for Phase 0 build verification.

- [ ] **Commit:** `git add -A && git commit -m "chore: init project directory structure"`

### Task 0.2: conanfile.txt + Top-Level CMakeLists.txt

- [ ] **Create `conanfile.txt`**
  ```ini
  [requires]
  poco/1.13.3
  taskflow/3.7.0

  [generators]
  CMakeDeps
  CMakeToolchain

  [options]
  poco:shared=False
  ```

- [ ] **Create top-level `CMakeLists.txt`**
  ```cmake
  cmake_minimum_required(VERSION 3.22)
  project(PluginPipeline VERSION 1.0.0 LANGUAGES CXX)

  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)

  find_package(Poco REQUIRED COMPONENTS Foundation Net Util)
  find_package(Taskflow REQUIRED)

  add_subdirectory(src/common)
  add_subdirectory(src/host)
  add_subdirectory(src/plugin_runtime)
  ```

- [ ] **Create `src/common/CMakeLists.txt`**
  ```cmake
  add_library(common INTERFACE)
  target_include_directories(common INTERFACE ${CMAKE_SOURCE_DIR}/include)
  target_link_libraries(common INTERFACE Poco::Foundation Poco::Net)
  ```

- [ ] **Create `src/host/CMakeLists.txt`**
  ```cmake
  add_executable(host main.cpp)
  target_link_libraries(host PRIVATE common Poco::Foundation Poco::Net Poco::Util Taskflow::Taskflow)
  target_include_directories(host PRIVATE ${CMAKE_SOURCE_DIR}/include)
  ```

- [ ] **Create `src/plugin_runtime/CMakeLists.txt`**
  ```cmake
  add_executable(plugin_process main.cpp)
  target_link_libraries(plugin_process PRIVATE common Poco::Foundation Poco::Net)
  target_include_directories(plugin_process PRIVATE ${CMAKE_SOURCE_DIR}/include)
  ```

- [ ] **Create empty `main.cpp` files**

  `src/host/main.cpp`:
  ```cpp
  int main(int argc, char* argv[]) {
      return 0;
  }
  ```

  `src/plugin_runtime/main.cpp`:
  ```cpp
  int main(int argc, char* argv[]) {
      return 0;
  }
  ```

- [ ] **Build verification**
  ```bash
  conan install . --build=missing -s compiler.libcxx=libstdc++11
  cmake --preset conan-default
  cmake --build build
  ```
  Expected: `build/src/host/host` and `build/src/plugin_runtime/plugin_process`

- [ ] **Commit:** `git add -A && git commit -m "chore: add conanfile and cmake build system"`

---

## Phase 1: Common Module

**Goal:** 实现所有模块共享的基础类型：Context（序列化/反序列化）、Message（UDS 协议编解码）、ErrorCode。

**Files:**
- Create: `include/common/ErrorCode.h`
- Create: `include/common/Context.h`
- Create: `src/common/Context.cpp`
- Create: `include/common/Message.h`
- Create: `src/common/Message.cpp`
- Create: `tests/CMakeLists.txt`
- Create: `tests/test_context.cpp`
- Create: `tests/test_message.cpp`

### Task 1.1: ErrorCode Enum

- [ ] **Create `include/common/ErrorCode.h`**
  Full source code in [ErrorCode.h](../../3-reference/implementation/src/include/common/ErrorCode.h)

- [ ] **Commit:** `git add include/common/ErrorCode.h && git commit -m "feat: add ErrorCode enum"`

### Task 1.2: Context Class (Serialization/Deserialization)

- [ ] **Create `include/common/Context.h`**
  Full source code in [Context.h](../../3-reference/implementation/src/include/common/Context.h)

- [ ] **Create `src/common/Context.cpp`**
  Full source code in [Context.cpp](../../3-reference/implementation/src/src/common/Context.cpp)

- [ ] **Create `tests/CMakeLists.txt`**
  ```cmake
  find_package(Threads REQUIRED)

  add_executable(test_context test_context.cpp)
  target_link_libraries(test_context PRIVATE common Threads::Threads)
  add_test(NAME test_context COMMAND test_context)

  add_executable(test_message test_message.cpp)
  target_link_libraries(test_message PRIVATE common Threads::Threads)
  add_test(NAME test_message COMMAND test_message)
  ```

- [ ] **Add tests subdirectory to top-level `CMakeLists.txt`** (after `add_subdirectory(src/plugin_runtime)`):
  ```cmake
  option(BUILD_TESTS "Build tests" ON)
  if(BUILD_TESTS)
      enable_testing()
      add_subdirectory(tests)
  endif()
  ```

- [ ] **Create `tests/test_context.cpp`**
  Full source code in [test_context.cpp](../../3-reference/implementation/tests/test_context.cpp)

- [ ] **Build and run test**
  ```bash
  cmake --build build && ./build/tests/test_context
  ```
  Expected output:
  ```
  PASS: test_set_get_string
  PASS: test_set_get_blob
  PASS: test_errors
  PASS: test_serialize_roundtrip
  PASS: test_merge
  PASS: test_empty_context
  All Context tests passed!
  ```

- [ ] **Commit:** `git add include/common/Context.h src/common/Context.cpp tests/test_context.cpp && git commit -m "feat: implement Context with serialization"`

### Task 1.3: Message Protocol (Codec + Stream)

- [ ] **Create `include/common/Message.h`**
  Full source code in [Message.h](../../3-reference/implementation/src/include/common/Message.h)

- [ ] **Create `src/common/Message.cpp`**
  Full source code in [Message.cpp](../../3-reference/implementation/src/src/common/Message.cpp)

- [ ] **Create `tests/test_message.cpp`**
  Full source code in [test_message.cpp](../../3-reference/implementation/tests/test_message.cpp)

- [ ] **Build and run test**
  ```bash
  cmake --build build && ./build/tests/test_message
  ```
  Expected:
  ```
  PASS: test_encode_decode
  PASS: test_empty_payload
  PASS: test_large_payload
  PASS: test_short_data_throws
  All Message tests passed!
  ```

- [ ] **Commit:** `git add include/common/Message.h src/common/Message.cpp tests/test_message.cpp && git commit -m "feat: implement Message codec and stream"`

---

## Phase 2: Plugin Interface Module

**Goal:** 定义插件 ABI 接口：FilterPlugin 基类、PluginVersion、PluginState、PluginFactory 宏。

**Files:**
- Create: `include/plugin/PluginVersion.h`
- Create: `include/plugin/PluginState.h`
- Create: `include/plugin/FilterPlugin.h`
- Create: `include/plugin/PluginFactory.h`
- Create: `tests/test_plugin_version.cpp`

### Task 2.1: PluginVersion + PluginState

- [ ] **Create `include/plugin/PluginVersion.h`**
  Full source code in [PluginVersion.h](../../3-reference/implementation/src/include/plugin/PluginVersion.h)

- [ ] **Create `include/plugin/PluginState.h`**
  Full source code in [PluginState.h](../../3-reference/implementation/src/include/plugin/PluginState.h)

- [ ] **Create `tests/test_plugin_version.cpp`**
  Full source code in [test_plugin_version.cpp](../../3-reference/implementation/tests/test_plugin_version.cpp)

- [ ] **Append to `tests/CMakeLists.txt`:**
  ```cmake
  add_executable(test_plugin_version test_plugin_version.cpp)
  target_link_libraries(test_plugin_version PRIVATE common)
  add_test(NAME test_plugin_version COMMAND test_plugin_version)
  ```

- [ ] **Build and run test:** `cmake --build build && ./build/tests/test_plugin_version`

- [ ] **Commit:** `git add include/plugin/PluginVersion.h include/plugin/PluginState.h tests/test_plugin_version.cpp && git commit -m "feat: add PluginVersion and PluginState"`

### Task 2.2: FilterPlugin Base Class + PluginFactory Macros

- [ ] **Create `include/plugin/FilterPlugin.h`**
  Full source code in [FilterPlugin.h](../../3-reference/implementation/src/include/plugin/FilterPlugin.h)

- [ ] **Create `include/plugin/PluginFactory.h`**
  Full source code in [PluginFactory.h](../../3-reference/implementation/src/include/plugin/PluginFactory.h)

- [ ] **Commit:** `git add include/plugin/FilterPlugin.h include/plugin/PluginFactory.h && git commit -m "feat: add FilterPlugin base class and PluginFactory macros"`

---

## Phase 3: ShmChannel (Shared Memory Channel)

**Goal:** 封装 Poco::SharedMemory，提供固定布局的读写操作。

**Files:**
- Create: `include/common/ShmChannel.h`
- Create: `src/common/ShmChannel.cpp`
- Create: `tests/test_shm_channel.cpp`

### Task 3.1: ShmChannel Implementation

- [ ] **Create `include/common/ShmChannel.h`**
  Full source code in [ShmChannel.h](../../3-reference/implementation/src/include/common/ShmChannel.h)

- [ ] **Create `src/common/ShmChannel.cpp`**
  Full source code in [ShmChannel.cpp](../../3-reference/implementation/src/src/common/ShmChannel.cpp)

- [ ] **Create `tests/test_shm_channel.cpp`**
  Full source code in [test_shm_channel.cpp](../../3-reference/implementation/tests/test_shm_channel.cpp)

- [ ] **Append to `tests/CMakeLists.txt`:**
  ```cmake
  add_executable(test_shm_channel test_shm_channel.cpp)
  target_link_libraries(test_shm_channel PRIVATE common Threads::Threads)
  add_test(NAME test_shm_channel COMMAND test_shm_channel)
  ```

- [ ] **Build and run test:** `cmake --build build && ./build/tests/test_shm_channel`

  Expected: 5 PASS.

- [ ] **Commit:** `git add include/common/ShmChannel.h src/common/ShmChannel.cpp tests/test_shm_channel.cpp && git commit -m "feat: implement ShmChannel shared memory wrapper"`

---

## Phase 4: Plugin Runtime (Sub-Process)

**Goal:** 实现 PluginRuntime + PluginLoader，构建 plugin_process 可执行文件。子进程能加载 .so、初始化插件、进入消息循环等待 Host 指令。

**Files:**
- Create: `include/plugin_runtime/PluginLoader.h`
- Create: `src/plugin_runtime/PluginLoader.cpp`
- Create: `include/plugin_runtime/PluginRuntime.h`
- Create: `src/plugin_runtime/PluginRuntime.cpp`
- Modify: `src/plugin_runtime/main.cpp`

### Task 4.1: PluginLoader (POCO ClassLoader Wrapper)

- [ ] **Create `include/plugin_runtime/PluginLoader.h`**
  Full source code in [PluginLoader.h](../../3-reference/implementation/src/include/plugin_runtime/PluginLoader.h)

- [ ] **Create `src/plugin_runtime/PluginLoader.cpp`**
  Full source code in [PluginLoader.cpp](../../3-reference/implementation/src/src/plugin_runtime/PluginLoader.cpp)

- [ ] **CMake update:** Add to `src/plugin_runtime/CMakeLists.txt`:
  ```cmake
  target_link_libraries(plugin_process PRIVATE ${CMAKE_DL_LIBS})
  ```

- [ ] **Commit:** `git add include/plugin_runtime/PluginLoader.h src/plugin_runtime/PluginLoader.cpp && git commit -m "feat: implement PluginLoader with POCO ClassLoader"`

### Task 4.2: PluginRuntime Message Loop

- [ ] **Create `include/plugin_runtime/PluginRuntime.h`**
  Full source code in [PluginRuntime.h](../../3-reference/implementation/src/include/plugin_runtime/PluginRuntime.h)

- [ ] **Create `src/plugin_runtime/PluginRuntime.cpp`**
  Full source code in [PluginRuntime.cpp](../../3-reference/implementation/src/src/plugin_runtime/PluginRuntime.cpp)

- [ ] **Modify `src/plugin_runtime/main.cpp`**
  Full source code in [plugin_runtime/main.cpp](../../3-reference/implementation/src/src/plugin_runtime/main.cpp)

- [ ] **Build verification:** `cmake --build build`
  Confirm `build/src/plugin_runtime/plugin_process` is generated.

- [ ] **Commit:** `git add include/plugin_runtime/PluginRuntime.h src/plugin_runtime/PluginRuntime.cpp src/plugin_runtime/main.cpp && git commit -m "feat: implement PluginRuntime with message loop"`

---

## Phase 5: Host Module

**Goal:** 实现 Host 端全部组件：PluginProcessManager（子进程管理）、ShmProxy（Taskflow 节点代理）、GraphBuilder（图构建）、PipelineContext（编排入口）。构建 host 可执行文件。

**Files:**
- Create: `include/host/PluginProcessManager.h`
- Create: `src/host/PluginProcessManager.cpp`
- Create: `include/host/ShmProxy.h`
- Create: `src/host/ShmProxy.cpp`
- Create: `include/host/GraphBuilder.h`
- Create: `src/host/GraphBuilder.cpp`
- Create: `include/host/PipelineContext.h`
- Create: `src/host/PipelineContext.cpp`
- Modify: `src/host/main.cpp`

### Task 5.1: PluginProcessManager

- [ ] **Create `include/host/PluginProcessManager.h`**
  Full source code in [PluginProcessManager.h](../../3-reference/implementation/src/include/host/PluginProcessManager.h)

- [ ] **Create `src/host/PluginProcessManager.cpp`**
  Full source code in [PluginProcessManager.cpp](../../3-reference/implementation/src/src/host/PluginProcessManager.cpp)

- [ ] **Note:** The `sendInitConfig` method has a known issue (sends filter name instead of config JSON). Fix involves:
  - Adding `std::string config` to `FilterProcess` struct
  - Setting `proc.config = filter.config` in `launch()`
  - Changing `sendInitConfig` to send `proc.config` instead of `proc.name`

  The corrected version is in the reference source.

- [ ] **Commit:** `git add include/host/PluginProcessManager.h src/host/PluginProcessManager.cpp && git commit -m "feat: implement PluginProcessManager"`

### Task 5.2: ShmProxy (Taskflow Node Proxy)

- [ ] **Create `include/host/ShmProxy.h`**
  Full source code in [ShmProxy.h](../../3-reference/implementation/src/include/host/ShmProxy.h)

- [ ] **Create `src/host/ShmProxy.cpp`**
  Full source code in [ShmProxy.cpp](../../3-reference/implementation/src/src/host/ShmProxy.cpp)

- [ ] **Commit:** `git add include/host/ShmProxy.h src/host/ShmProxy.cpp && git commit -m "feat: implement ShmProxy"`

### Task 5.3: GraphBuilder + PipelineContext + host main

- [ ] **Create `include/host/GraphBuilder.h`**
  Full source code in [GraphBuilder.h](../../3-reference/implementation/src/include/host/GraphBuilder.h)

- [ ] **Create `src/host/GraphBuilder.cpp`**
  Full source code in [GraphBuilder.cpp](../../3-reference/implementation/src/src/host/GraphBuilder.cpp)

- [ ] **Create `include/host/PipelineContext.h`**
  Full source code in [PipelineContext.h](../../3-reference/implementation/src/include/host/PipelineContext.h)

- [ ] **Create `src/host/PipelineContext.cpp`**
  Full source code in [PipelineContext.cpp](../../3-reference/implementation/src/src/host/PipelineContext.cpp)

- [ ] **Create `src/host/main.cpp`**
  Full source code in [host/main.cpp](../../3-reference/implementation/src/src/host/main.cpp)

- [ ] **Update `src/host/CMakeLists.txt`:**
  ```cmake
  add_executable(host
      main.cpp
      PluginProcessManager.cpp
      ShmProxy.cpp
      GraphBuilder.cpp
      PipelineContext.cpp
  )
  target_link_libraries(host PRIVATE
      common
      Poco::Foundation
      Poco::Net
      Poco::Util
      Poco::JSON
      Taskflow::Taskflow
      ${CMAKE_DL_LIBS}
  )
  target_include_directories(host PRIVATE ${CMAKE_SOURCE_DIR}/include)
  ```

- [ ] **Build verification:** `cmake --build build`
  Confirm `build/src/host/host` is generated.
  Note: host can compile but requires Phase 6 plugins to run.

- [ ] **Commit:** `git add include/host/GraphBuilder.h src/host/GraphBuilder.cpp include/host/PipelineContext.h src/host/PipelineContext.cpp src/host/main.cpp src/host/CMakeLists.txt && git commit -m "feat: implement GraphBuilder, PipelineContext, host main"`

---

## Phase 6: Example Plugins

**Goal:** 实现 4 个示例插件（decoder, normalize, analyze, encoder），构建为 .so 动态库。

**Files:**
- Create: `plugins/CMakeLists.txt`
- Create: `plugins/decoder/CMakeLists.txt`
- Create: `plugins/decoder/DecoderPlugin.cpp`
- Create: `plugins/normalize/CMakeLists.txt`
- Create: `plugins/normalize/NormalizePlugin.cpp`
- Create: `plugins/analyze/CMakeLists.txt`
- Create: `plugins/analyze/AnalyzePlugin.cpp`
- Create: `plugins/encoder/CMakeLists.txt`
- Create: `plugins/encoder/EncoderPlugin.cpp`

### Task 6.1: Plugin Build System

- [ ] **Create `plugins/CMakeLists.txt`**
  ```cmake
  add_subdirectory(decoder)
  add_subdirectory(normalize)
  add_subdirectory(analyze)
  add_subdirectory(encoder)
  ```

- [ ] **Create `plugins/decoder/CMakeLists.txt`** (same pattern for normalize, analyze, encoder):
  ```cmake
  add_library(decoder SHARED DecoderPlugin.cpp)
  target_include_directories(decoder PRIVATE ${CMAKE_SOURCE_DIR}/include)
  target_link_libraries(decoder Poco::Foundation)
  set_target_properties(decoder PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins")
  ```

- [ ] **Add `add_subdirectory(plugins)` to top-level `CMakeLists.txt`** (verify it exists).

### Task 6.2: DecoderPlugin

- [ ] **Create `plugins/decoder/DecoderPlugin.cpp`**
  Full source code in [DecoderPlugin.cpp](../../3-reference/implementation/src/plugins/decoder/DecoderPlugin.cpp)
  *(Note: plugin source files live in the original project's `plugins/` directory; reference extracted here does not currently include them — see original `IMPLEMENTATION-PLAN.md` for the full source.)*

### Task 6.3: NormalizePlugin

- [ ] **Create `plugins/normalize/NormalizePlugin.cpp`**
  Full source code in the original project's `plugins/normalize/NormalizePlugin.cpp` (see `IMPLEMENTATION-PLAN.md` § Task 6.3).

### Task 6.4: AnalyzePlugin

- [ ] **Create `plugins/analyze/AnalyzePlugin.cpp`**
  Full source code in the original project's `plugins/analyze/AnalyzePlugin.cpp` (see `IMPLEMENTATION-PLAN.md` § Task 6.4).

### Task 6.5: EncoderPlugin

- [ ] **Create `plugins/encoder/EncoderPlugin.cpp`**
  Full source code in the original project's `plugins/encoder/EncoderPlugin.cpp` (see `IMPLEMENTATION-PLAN.md` § Task 6.5).

### Task 6.6: Build and Verify Plugins

- [ ] **Build:** `cmake --build build`
- [ ] **Verify:** `ls build/plugins/*.so`
  Expected:
  ```
  build/plugins/libanalyze.so
  build/plugins/libdecoder.so
  build/plugins/libencoder.so
  build/plugins/libnormalize.so
  ```

- [ ] **Commit:** `git add plugins/ && git commit -m "feat: add 4 example filter plugins"`

---

## Phase 7: Integration Test & Demo

**Goal:** 编写集成测试验证完整管道执行，提供脚本辅助运行 Demo。

**Files:**
- Create: `tests/test_pipeline_integration.cpp`
- Create: `scripts/run_demo.sh`
- Modify: `tests/CMakeLists.txt`

### Task 7.1: Integration Test

- [ ] **Create `tests/test_pipeline_integration.cpp`**
  Full source code in [test_pipeline_integration.cpp](../../3-reference/implementation/tests/test_pipeline_integration.cpp)

- [ ] **Add `setConfig` to PipelineContext** (in `include/host/PipelineContext.h`):
  ```cpp
  void setConfig(const PipelineConfig& config) { config_ = config; }
  ```

- [ ] **Append to `tests/CMakeLists.txt`:**
  ```cmake
  add_executable(test_pipeline_integration test_pipeline_integration.cpp)
  target_link_libraries(test_pipeline_integration PRIVATE common Threads::Threads)
  add_test(NAME test_pipeline_integration COMMAND test_pipeline_integration)
  ```

- [ ] **Build and run all tests:**
  ```bash
  cmake --build build && ctest --output-on-failure
  ```
  Expected: All tests PASS.

- [ ] **Create `scripts/run_demo.sh`**
  ```bash
  #!/bin/bash
  set -e

  SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
  PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
  BUILD_DIR="$PROJECT_DIR/build"

  echo "=== Plugin Pipeline Demo ==="
  echo ""

  # Check prerequisites
  if [ ! -f "$BUILD_DIR/src/host/host" ]; then
      echo "Building project..."
      cmake --build "$BUILD_DIR"
  fi

  # Run the pipeline
  echo "Starting pipeline..."
  "$BUILD_DIR/src/host/host" --config "$PROJECT_DIR/config/pipeline.json" 2>&1

  echo ""
  echo "=== Demo Complete ==="
  ```

- [ ] **Set execution permissions:** `chmod +x scripts/run_demo.sh`

- [ ] **Commit:** `git add tests/test_pipeline_integration.cpp tests/CMakeLists.txt scripts/run_demo.sh && git commit -m "test: add integration tests and demo script"`

---

## Module Dependency Graph (Build Order)

```
Phase 0 (Build System)
   │
   ▼
Phase 1 (Common: ErrorCode, Context, Message)
   │
   ▼
Phase 2 (Plugin Interface: FilterPlugin, Version, State, Factory)
   │
   ▼
Phase 3 (ShmChannel) ──────────────────────────┐
   │                                             │
   ▼                                             ▼
Phase 4 (Plugin Runtime: PluginLoader,      Phase 5 (Host: PluginProcessManager,
         PluginRuntime, plugin_process)           ShmProxy, GraphBuilder,
                                                  PipelineContext, host)
   │
   ▼
Phase 6 (Example Plugins: .so)
   │
   ▼
Phase 7 (Integration Test & Demo)
```

Each Phase requires independent build + test passing before moving to the next. Phase 4 and Phase 5 can be parallelized (they depend only on Phases 1–3), but sequential execution is recommended.
