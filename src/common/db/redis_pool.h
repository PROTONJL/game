#pragma once

#include <string>
#include <memory>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <hiredis/hiredis.h>

namespace common {
namespace cache {

class RedisConnection {
public:
    RedisConnection(const std::string& host, int port, const std::string& password);
    ~RedisConnection();
    
    // 获取原生连接
    redisContext* getContext() { return context_; }
    
    // 检查连接是否有效
    bool isValid() const;
    
    // 执行命令（带超时）
    redisReply* executeCommand(const char* format, ...);
    
private:
    redisContext* context_;
    std::string host_;
    int port_;
    std::string password_;
};

class RedisConnectionPool {
public:
    static RedisConnectionPool& getInstance();
    
    // 初始化连接池
    void init(const std::string& host = "127.0.0.1", int port = 6379,
             const std::string& password = "",
             size_t initialSize = 5,      // 初始连接数
             size_t maxSize = 20,         // 最大连接数
             int commandTimeoutMs = 1000); // 命令超时(毫秒)
    
    // 获取连接
    std::shared_ptr<RedisConnection> getConnection();
    
    // 释放连接
    void releaseConnection(std::shared_ptr<RedisConnection> conn);
    
    // 关闭连接池
    void shutdown();
    
    // 获取连接池状态
    struct PoolStats {
        size_t activeConnections;
        size_t idleConnections;
        size_t totalCreated;
        size_t totalDestroyed;
        size_t totalAcquired;
        size_t totalReleased;
    };
    PoolStats getStats() const;
    
    // 定时健康检查
    void healthCheck();
    
private:
    RedisConnectionPool() = default;
    ~RedisConnectionPool();
    RedisConnectionPool(const RedisConnectionPool&) = delete;
    RedisConnectionPool& operator=(const RedisConnectionPool&) = delete;
    
    std::queue<std::shared_ptr<RedisConnection>> pool_;
    std::mutex mutex_;
    std::condition_variable cv_;
    
    std::string host_;
    int port_;
    std::string password_;
    
    size_t initialSize_;
    size_t maxSize_;
    int commandTimeoutMs_;
    
    // 连接池状态
    size_t activeConnections_;
    size_t totalCreated_;
    size_t totalDestroyed_;
    size_t totalAcquired_;
    size_t totalReleased_;
    
    bool isShutdown_;
};

} // namespace cache
} // namespace common
