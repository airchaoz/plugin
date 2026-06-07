add_library(normalize SHARED NormalizePlugin.cpp)
target_include_directories(normalize PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(normalize Poco::Foundation)
set_target_properties(normalize PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins")
