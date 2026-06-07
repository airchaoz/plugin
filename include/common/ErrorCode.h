#pragma once
#include <cstdint>

enum class ErrorCode : int {
    SUCCESS                  = 0,
    UNKNOWN                  = 1,
    NOT_IMPLEMENTED          = 2,

    CONFIG_NOT_FOUND         = 100,
    CONFIG_PARSE_ERROR       = 101,
    CONFIG_INVALID_FILTER    = 102,
    CONFIG_CYCLE_DETECTED    = 103,

    PROCESS_LAUNCH_FAILED    = 200,
    PROCESS_CRASHED          = 201,
    PROCESS_TIMEOUT          = 202,
    PROCESS_CONNECT_FAILED   = 203,
    PROCESS_RESTART_EXCEEDED = 204,

    PLUGIN_LOAD_FAILED       = 300,
    PLUGIN_VERSION_MISMATCH  = 301,
    PLUGIN_SYMBOL_NOT_FOUND  = 302,
    PLUGIN_CREATE_FAILED     = 303,
    PLUGIN_INIT_FAILED       = 304,

    SHM_CREATE_FAILED        = 400,
    SHM_OPEN_FAILED          = 401,
    SHM_WRITE_OVERFLOW       = 402,
    SOCKET_CONNECT_FAILED    = 403,
    SOCKET_BIND_FAILED       = 404,
    MESSAGE_SEND_FAILED      = 405,
    MESSAGE_RECV_FAILED      = 406,
};
