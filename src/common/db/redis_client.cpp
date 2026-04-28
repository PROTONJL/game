#include "redis_client.h"
#include "../log/logger.h"

namespace common {
namespace cache {

RedisClient& RedisClient::getInstance() {
    static RedisClient instance;
    return instance;
}

void RedisClient::init(const std::string& host, int port, const std::string& password) {
    context_ = redisConnect(host.c_str(), port);
    
    if (context_->err) {
        LOG_ERROR("Redis connection failed: " + std::string(context_->errstr));
        redisFree(context_);
        context_ = nullptr;
        throw std::runtime_error("Redis connection failed");
    }
    
    // 如果有密码，进行认证
    if (!password.empty()) {
        redisReply* reply = (redisReply*)redisCommand(context_, "AUTH %s", password.c_str());
        if (reply && reply->type == REDIS_REPLY_ERROR) {
            LOG_ERROR("Redis authentication failed");
            freeReplyObject(reply);
            redisFree(context_);
            context_ = nullptr;
            throw std::runtime_error("Redis authentication failed");
        }
        if (reply) {
            freeReplyObject(reply);
        }
    }
    
    LOG_INFO("Redis connected to " + host + ":" + std::to_string(port));
}

bool RedisClient::set(const std::string& key, const std::string& value, int ttl) {
    if (!context_) {
        LOG_ERROR("Redis not initialized");
        return false;
    }
    
    redisReply* reply = nullptr;
    
    if (ttl > 0) {
        reply = (redisReply*)redisCommand(context_, "SETEX %s %d %s", 
                                         key.c_str(), ttl, value.c_str());
    } else {
        reply = (redisReply*)redisCommand(context_, "SET %s %s", 
                                         key.c_str(), value.c_str());
    }
    
    bool success = false;
    if (reply) {
        success = (reply->type == REDIS_REPLY_STATUS);
        freeReplyObject(reply);
    }
    
    return success;
}

std::string RedisClient::get(const std::string& key) {
    if (!context_) {
        LOG_ERROR("Redis not initialized");
        return "";
    }
    
    redisReply* reply = (redisReply*)redisCommand(context_, "GET %s", key.c_str());
    
    std::string value;
    if (reply && reply->type == REDIS_REPLY_STRING) {
        value = std::string(reply->str, reply->len);
    }
    
    if (reply) {
        freeReplyObject(reply);
    }
    
    return value;
}

bool RedisClient::del(const std::string& key) {
    if (!context_) {
        LOG_ERROR("Redis not initialized");
        return false;
    }
    
    redisReply* reply = (redisReply*)redisCommand(context_, "DEL %s", key.c_str());
    
    bool success = false;
    if (reply && reply->type == REDIS_REPLY_INTEGER && reply->integer > 0) {
        success = true;
    }
    
    if (reply) {
        freeReplyObject(reply);
    }
    
    return success;
}

bool RedisClient::exists(const std::string& key) {
    if (!context_) {
        LOG_ERROR("Redis not initialized");
        return false;
    }
    
    redisReply* reply = (redisReply*)redisCommand(context_, "EXISTS %s", key.c_str());
    
    bool exists = false;
    if (reply && reply->type == REDIS_REPLY_INTEGER && reply->integer > 0) {
        exists = true;
    }
    
    if (reply) {
        freeReplyObject(reply);
    }
    
    return exists;
}

bool RedisClient::expire(const std::string& key, int seconds) {
    if (!context_) {
        LOG_ERROR("Redis not initialized");
        return false;
    }
    
    redisReply* reply = (redisReply*)redisCommand(context_, "EXPIRE %s %d", 
                                                 key.c_str(), seconds);
    
    bool success = false;
    if (reply && reply->type == REDIS_REPLY_INTEGER && reply->integer == 1) {
        success = true;
    }
    
    if (reply) {
        freeReplyObject(reply);
    }
    
    return success;
}

RedisClient::~RedisClient() {
    if (context_) {
        redisFree(context_);
        context_ = nullptr;
    }
}

} // namespace cache
} // namespace common
