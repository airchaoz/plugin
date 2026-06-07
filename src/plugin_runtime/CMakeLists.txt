add_executable(plugin_process
    main.cpp
    PluginLoader.cpp
    PluginRuntime.cpp
)
target_link_libraries(plugin_process PRIVATE common Poco::Foundation Poco::Net ${CMAKE_DL_LIBS})
target_include_directories(plugin_process PRIVATE ${CMAKE_SOURCE_DIR}/include)
