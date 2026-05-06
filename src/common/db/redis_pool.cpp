#include "redis_pool.h"
#include "../log/logger.h"
#include <cstdarg>
#include <chrono>

namespace common {
namespace cache {

RedisConnection::RedisConnection(const std::string& host, int port, const std::string& password)
    : context_(nullptr), host_(host), port_(port), password_(password) {
    context_ = redisConnect(host.c_str(), port);
    
    if (!context_ || context_->err) {
        std::string err = context_ ? context_->errstr : "Failed to create context";
        LOG_ERROR("Redis connection failed: " + err);
        if (context_) {
            redisFree(context_);
            context_ = nullptr;
        }
        throw std::runtime_error("Redis connection failed: " + err);
    }
    
    // 设置超时
    struct timeval tv;
    tv.tv_sec = 1;
    tv.tv_usec = 0;
    redisSetTimeout(context_, tv);
    
    // 认证
    if (!password.empty()) {
        redisReply* reply = (redisReply*)redisCommand(context_, "AUTH %s", password.c_str());
        if (reply && reply->type == REDIS_REPLY_ERROR) {
            std::string err = reply->str ? reply->str : "Unknown error";
            LOG_ERROR("Redis authentication failed: " + err);
            freeReplyObject(reply);
            redisFree(context_);
            context_ = nullptr;
            throw std::runtime_error("Redis authentication failed");
        }
        if (reply) {
            freeReplyObject(reply);
        }
    }
    
    LOG_DEBUG("Redis connection established to " + host + ":" + std::to_string(port));
}

RedisConnection::~RedisConnection() {
    if (context_) {
        redisFree(context_);
        context_ = nullptr;
    }
}

bool RedisConnection::isValid() const {
    // 简单检查：context 存在且没有错误标志
    return (context_ != nullptr && context_->err == 0);
}

redisReply* RedisConnection::executeCommand(const char* format, ...) {
    if (!context_) {
        return nullptr;
    }
    
    va_list args;
    va_start(args, format);
    redisReply* reply = (redisReply*)redisvCommand(context_, format, args);
    va_end(args);
    
    return reply;
}

// RedisConnectionPool implementation
RedisConnectionPool& RedisConnectionPool::getInstance() {
    static RedisConnectionPool instance;
    return instance;
}

void RedisConnectionPool::init(const std::string& host, int port,
                               const std::string& password,
                               size_t initialSize, size_t maxSize,
                               int commandTimeoutMs) {
    host_ = host;
    port_ = port;
    password_ = password;
    initialSize_ = initialSize;
    maxSize_ = maxSize;
    commandTimeoutMs_ = commandTimeoutMs;
    
    activeConnections_ = 0;
    totalCreated_ = 0;
    totalDestroyed_ = 0;
    totalAcquired_ = 0;
    totalReleased_ = 0;
    isShutdown_ = false;
    
    // 懒加载：只创建初始连接数
    for (size_t i = 0; i < initialSize_; ++i) {
        try {
            auto conn = std::make_shared<RedisConnection>(host_, port_, password_);
            pool_.push(conn);
            activeConnections_++;
            totalCreated_++;
        } catch (const std::exception& e) {
            LOG_ERROR("Failed to create initial Redis connection: " + std::string(e.what()));
        }
    }
    
    LOG_INFO("Redis connection pool initialized: initial=" + std::to_string(initialSize_) +
             ", max=" + std::to_string(maxSize_) +
             ", timeout=" + std::to_string(commandTimeoutMs_) + "ms");
}

std::shared_ptr<RedisConnection> RedisConnectionPool::getConnection() {
    std::unique_lock<std::mutex> lock(mutex_);
    
    if (isShutdown_) {
        LOG_ERROR("Connection pool is shutdown");
        return nullptr;
    }
    
    // 等待可用连接（带超时）
    bool hasConnection = cv_.wait_for(lock, std::chrono::milliseconds(1000), [this]() {
        return !pool_.empty() || isShutdown_;
    });
    
    if (isShutdown_) {
        return nullptr;
    }
    
    // 超时处理
    if (!hasConnection || pool_.empty()) {
        // 如果还没达到最大连接数，创建新连接
        if (activeConnections_ < maxSize_) {
            LOG_WARN("Redis pool exhausted, creating new connection (active=" + 
                    std::to_string(activeConnections_) + "/" + std::to_string(maxSize_) + ")");
            
            try {
                auto conn = std::make_shared<RedisConnection>(host_, port_, password_);
                activeConnections_++;
                totalCreated_++;
                totalAcquired_++;
                return conn;
            } catch (const std::exception& e) {
                LOG_ERROR("Failed to create new Redis connection: " + std::string(e.what()));
                return nullptr;
            }
        }
        
        LOG_ERROR("Redis pool timeout after 1000ms");
        return nullptr;
    }
    
    auto conn = pool_.front();
    pool_.pop();
    totalAcquired_++;
    
    // 检查连接是否仍然有效
    if (!conn->isValid()) {
        LOG_WARN("Got invalid Redis connection, creating new one");
        activeConnections_--;
        totalDestroyed_++;
        
        try {
            conn = std::make_shared<RedisConnection>(host_, port_, password_);
            activeConnections_++;
            totalCreated_++;
        } catch (const std::exception& e) {
            LOG_ERROR("Failed to create new Redis connection: " + std::string(e.what()));
            return nullptr;
        }
    }
    
    return conn;
}

void RedisConnectionPool::releaseConnection(std::shared_ptr<RedisConnection> conn) {
    if (!conn) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(mutex_);
    totalReleased_++;
    
    if (isShutdown_) {
        activeConnections_--;
        totalDestroyed_++;
        return;
    }
    
    // 直接放回连接池，不进行 isValid 检查（避免额外的 PING 开销）
    // 如果连接真的失效，下次 getConnection 时会检测并替换
    pool_.push(conn);
    cv_.notify_one();
}

void RedisConnectionPool::shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (isShutdown_) {
        return;
    }
    
    isShutdown_ = true;
    
    while (!pool_.empty()) {
        pool_.pop();
        totalDestroyed_++;
    }
    
    activeConnections_ = 0;
    
    LOG_INFO("Redis connection pool shutdown: total_created=" + std::to_string(totalCreated_) +
             ", total_destroyed=" + std::to_string(totalDestroyed_) +
             ", total_acquired=" + std::to_string(totalAcquired_));
    
    cv_.notify_all();
}

RedisConnectionPool::PoolStats RedisConnectionPool::getStats() const {
    return PoolStats {
        activeConnections_,
        pool_.size(),
        totalCreated_,
        totalDestroyed_,
        totalAcquired_,
        totalReleased_
    };
}

void RedisConnectionPool::healthCheck() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (isShutdown_) {
        return;
    }
    
    std::queue<std::shared_ptr<RedisConnection>> validConnections;
    size_t invalidCount = 0;
    
    while (!pool_.empty()) {
        auto conn = pool_.front();
        pool_.pop();
        
        if (conn->isValid()) {
            validConnections.push(conn);
        } else {
            invalidCount++;
            totalDestroyed_++;
            LOG_WARN("Health check: removed invalid idle Redis connection");
        }
    }
    
    pool_ = std::move(validConnections);
    activeConnections_ -= invalidCount;
    
    // 补充连接到初始大小
    size_t neededConnections = initialSize_ - pool_.size();
    if (neededConnections > 0 && activeConnections_ < maxSize_) {
        for (size_t i = 0; i < neededConnections && activeConnections_ < maxSize_; ++i) {
            try {
                auto conn = std::make_shared<RedisConnection>(host_, port_, password_);
                pool_.push(conn);
                activeConnections_++;
                totalCreated_++;
            } catch (const std::exception& e) {
                LOG_ERROR("Health check: failed to create replacement Redis connection: " + std::string(e.what()));
                break;
            }
        }
    }
    
    if (invalidCount > 0) {
        LOG_INFO("Redis health check completed: removed=" + std::to_string(invalidCount) +
                 ", active=" + std::to_string(activeConnections_) +
                 ", idle=" + std::to_string(pool_.size()));
    }
}

RedisConnectionPool::~RedisConnectionPool() {
    shutdown();
}

} // namespace cache
} // namespace common
