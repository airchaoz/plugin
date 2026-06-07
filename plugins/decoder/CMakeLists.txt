add_library(decoder SHARED DecoderPlugin.cpp)
target_include_directories(decoder PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(decoder Poco::Foundation)
set_target_properties(decoder PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins")
