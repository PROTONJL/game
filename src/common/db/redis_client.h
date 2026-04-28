#pragma once

#include <string>
#include <memory>
#include <hiredis/hiredis.h>

namespace common {
namespace cache {

class RedisClient {
public:
    static RedisClient& getInstance();
    
    // 初始化Redis连接
    void init(const std::string& host = "127.0.0.1", int port = 6379, 
             const std::string& password = "");
    
    // 设置键值
    bool set(const std::string& key, const std::string& value, int ttl = 0);
    
    // 获取键值
    std::string get(const std::string& key);
    
    // 删除键
    bool del(const std::string& key);
    
    // 检查键是否存在
    bool exists(const std::string& key);
    
    // 设置过期时间
    bool expire(const std::string& key, int seconds);
    
private:
    RedisClient() = default;
    ~RedisClient();
    RedisClient(const RedisClient&) = delete;
    RedisClient& operator=(const RedisClient&) = delete;
    
    redisContext* context_ = nullptr;
};

} // namespace cache
} // namespace common
