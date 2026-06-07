add_executable(host main.cpp)
target_link_libraries(host PRIVATE common Poco::Foundation Poco::Net Poco::Util Poco::JSON Taskflow::Taskflow ${CMAKE_DL_LIBS})
target_include_directories(host PRIVATE ${CMAKE_SOURCE_DIR}/include)
