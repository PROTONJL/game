#include "password_hasher.h"
#include "../log/logger.h"
#include <crypt.h>
#include <cstdlib>
#include <cstring>
#include <random>

namespace common {
namespace security {

std::string PasswordHasher::hashPassword(const std::string& password) {
    if (password.empty()) {
        LOG_ERROR("Cannot hash empty password");
        return "";
    }
    
    // 生成随机盐值（16字符）
    const char* salt_chars = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789./";
    std::string salt = "$6$rounds=100000$"; // SHA512-crypt with 100000 rounds
    
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, 63);
    
    for (int i = 0; i < 16; ++i) {
        salt += salt_chars[dis(gen)];
    }
    salt += "$";
    
    // 使用 crypt_r 进行哈希
    struct crypt_data data;
    data.initialized = 0;
    
    char* hashed = crypt_r(password.c_str(), salt.c_str(), &data);
    if (hashed == nullptr) {
        LOG_ERROR("Failed to hash password using crypt_r");
        return "";
    }
    
    std::string result(hashed);
    LOG_DEBUG("Password hashed successfully with SHA512-crypt (100000 rounds)");
    return result;
}

bool PasswordHasher::verifyPassword(const std::string& password, const std::string& hash) {
    if (password.empty() || hash.empty()) {
        LOG_WARN("Empty password or hash provided for verification");
        return false;
    }
    
    // 验证哈希格式
    if (!isValidHash(hash)) {
        LOG_WARN("Invalid hash format");
        return false;
    }
    
    // 使用相同的盐值重新哈希并比较
    struct crypt_data data;
    data.initialized = 0;
    
    char* recomputed = crypt_r(password.c_str(), hash.c_str(), &data);
    if (recomputed == nullptr) {
        LOG_ERROR("crypt_r failed during verification");
        return false;
    }
    
    // 比较哈希值
    bool match = (strcmp(recomputed, hash.c_str()) == 0);
    return match;
}

bool PasswordHasher::isValidHash(const std::string& hash) {
    // SHA512-crypt 格式：$6$rounds=N$salt$hash 或 $6$salt$hash
    // 最小长度：$6$ + 最少盐值 + $ + hash
    if (hash.length() < 20) {
        return false;
    }
    
    // 检查前缀
    if (hash.substr(0, 3) != "$6$") {
        return false;
    }
    
    return true;
}

} // namespace security
} // namespace common
