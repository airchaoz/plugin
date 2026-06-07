add_library(common INTERFACE)
target_include_directories(common INTERFACE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(common INTERFACE Poco::Foundation Poco::Net)
