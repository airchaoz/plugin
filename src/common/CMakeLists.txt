add_library(common STATIC
    Message.cpp
    ShmChannel.cpp
)
target_include_directories(common PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(common PUBLIC Poco::Foundation Poco::Net)
