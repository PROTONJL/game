#pragma once

#include <cstdint>

namespace common {
namespace protocol {

// 消息ID定义
enum class MessageId : uint32_t {
    // 登录相关 (1000-1999)
    LOGIN_REQUEST = 1001,
    LOGIN_RESPONSE = 1002,
    REGISTER_REQUEST = 1003,
    REGISTER_RESPONSE = 1004,
    LOGOUT_REQUEST = 1005,
    
    // 匹配相关 (2000-2999)
    MATCH_REQUEST = 2001,
    MATCH_RESPONSE = 2002,
    MATCH_CANCEL = 2003,
    ROOM_ASSIGNED = 2004,
    
    // 战斗相关 (3000-3999)
    GAME_START = 3001,
    GAME_FRAME = 3002,
    GAME_END = 3003,
    PLAYER_ACTION = 3004,
    
    // 数据相关 (4000-4999)
    QUERY_PROFILE = 4001,
    PROFILE_RESPONSE = 4002,
    UPDATE_STATS = 4003,
    
    // 心跳 (5000-5999)
    HEARTBEAT = 5001,
    HEARTBEAT_ACK = 5002,
    
    // 错误 (6000-6999)
    ERROR_MESSAGE = 6001
};

// 响应码
enum class ResponseCode : uint32_t {
    SUCCESS = 0,
    FAILED = 1,
    INVALID_PARAMS = 2,
    USER_NOT_FOUND = 3,
    USER_ALREADY_EXISTS = 4,
    INVALID_TOKEN = 5,
    SERVER_ERROR = 6,
    MATCH_TIMEOUT = 7,
    ROOM_FULL = 8
};

} // namespace protocol
} // namespace common
