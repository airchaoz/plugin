cmake_minimum_required(VERSION 3.22)
project(PluginPipeline VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(DCMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Poco REQUIRED COMPONENTS Foundation Net Util)
find_package(Taskflow REQUIRED)

add_subdirectory(src/common)
add_subdirectory(src/host)
add_subdirectory(src/plugin_runtime)
add_subdirectory(plugins)

option(BUILD_TESTS "Build tests" ON)
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
