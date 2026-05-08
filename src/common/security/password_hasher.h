#pragma once

#include <string>

namespace common {
namespace security {

class PasswordHasher {
public:
    // 哈希密码（使用SHA512-crypt，100000轮迭代）
    // 返回格式：$6$rounds=100000$salt$hash
    static std::string hashPassword(const std::string& password);
    
    // 验证密码
    // 返回true表示密码匹配，false表示不匹配
    static bool verifyPassword(const std::string& password, const std::string& hash);
    
    // 检查哈希格式是否有效
    static bool isValidHash(const std::string& hash);
};

} // namespace security
} // namespace common
