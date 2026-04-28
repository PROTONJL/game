#pragma once

#include <string>
#include <cstdint>
#include <chrono>

namespace common {
namespace utils {

// Token生成和管理
class TokenManager {
public:
    // 生成Token
    static std::string generateToken(uint64_t uid);
    
    // 验证Token
    static bool validateToken(const std::string& token, uint64_t& uid);
    
    // 从Token中提取UID
    static uint64_t getUidFromToken(const std::string& token);
};

// 时间工具
class TimeUtils {
public:
    // 获取当前时间戳（毫秒）
    static int64_t currentTimeMillis();
    
    // 获取当前时间戳（秒）
    static int64_t currentTimeSeconds();
    
    // 格式化时间
    static std::string formatTime(int64_t timestamp);
};

// UUID生成
class UuidGenerator {
public:
    static std::string generateUuid();
};

} // namespace utils
} // namespace common
