#include "token.h"
#include <sstream>
#include <iomanip>
#include <random>
#include <uuid/uuid.h>

namespace common {
namespace utils {

std::string TokenManager::generateToken(uint64_t uid) {
    // 生成随机字符串作为token
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, 15);
    
    std::stringstream ss;
    ss << std::hex << uid << "_";
    
    for (int i = 0; i < 32; ++i) {
        ss << dis(gen);
    }
    
    return ss.str();
}

bool TokenManager::validateToken(const std::string& token, uint64_t& uid) {
    if (token.empty()) {
        return false;
    }
    
    // 查找分隔符
    auto pos = token.find('_');
    if (pos == std::string::npos) {
        return false;
    }
    
    try {
        // 提取UID部分
        std::string uidStr = token.substr(0, pos);
        uid = std::stoull(uidStr, nullptr, 16);
        
        // 验证token格式（简单验证）
        if (token.length() < 34) { // uid(至少1) + _(1) + random(32)
            return false;
        }
        
        return true;
    } catch (...) {
        return false;
    }
}

uint64_t TokenManager::getUidFromToken(const std::string& token) {
    uint64_t uid = 0;
    validateToken(token, uid);
    return uid;
}

int64_t TimeUtils::currentTimeMillis() {
    auto now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
}

int64_t TimeUtils::currentTimeSeconds() {
    auto now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    return std::chrono::duration_cast<std::chrono::seconds>(duration).count();
}

std::string TimeUtils::formatTime(int64_t timestamp) {
    auto time_t_val = static_cast<time_t>(timestamp / 1000);
    struct tm tm_info;
    
#ifdef _WIN32
    localtime_s(&tm_info, &time_t_val);
#else
    localtime_r(&time_t_val, &tm_info);
#endif
    
    char buffer[64];
    strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &tm_info);
    
    return std::string(buffer);
}

std::string UuidGenerator::generateUuid() {
    uuid_t uuid;
    uuid_generate(uuid);
    
    char uuidStr[37];
    uuid_unparse_lower(uuid, uuidStr);
    
    return std::string(uuidStr);
}

} // namespace utils
} // namespace common
