add_library(encoder SHARED EncoderPlugin.cpp)
target_include_directories(encoder PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(encoder Poco::Foundation)
set_target_properties(encoder PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins")
