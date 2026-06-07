add_library(analyze SHARED AnalyzePlugin.cpp)
target_include_directories(analyze PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(analyze Poco::Foundation)
set_target_properties(analyze PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins")
