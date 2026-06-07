find_package(Threads REQUIRED)

add_executable(test_context test_context.cpp)
target_link_libraries(test_context PRIVATE common Threads::Threads)
add_test(NAME test_context COMMAND test_context)

add_executable(test_message test_message.cpp)
target_link_libraries(test_message PRIVATE common Threads::Threads)
add_test(NAME test_message COMMAND test_message)

add_executable(test_plugin_version test_plugin_version.cpp)
target_link_libraries(test_plugin_version PRIVATE common)
add_test(NAME test_plugin_version COMMAND test_plugin_version)

add_executable(test_shm_channel test_shm_channel.cpp)
target_link_libraries(test_shm_channel PRIVATE common Threads::Threads)
add_test(NAME test_shm_channel COMMAND test_shm_channel)
