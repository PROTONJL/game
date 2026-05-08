#include "data_server.h"
#include "../common/log/logger.h"
#include "../common/protocol/message_id.h"
#include "../common/db/resource_manager.h"
#include "../common/db/redis_pool.h"
#include <event2/buffer.h>
#include <nlohmann/json.hpp>
#include <mysql_connection.h>
#include <cppconn/prepared_statement.h>
#include <cppconn/resultset.h>
#include <arpa/inet.h>
#include <cstring>

using json = nlohmann::json;

namespace data {

DataServer::DataServer() : base_(nullptr), listener_(nullptr) {
}

DataServer::~DataServer() {
    stop();
}

bool DataServer::start(uint16_t port) {
    LOG_INFO("Starting DataServer...");
    
    // 创建event_base
    base_ = event_base_new();
    if (!base_) {
        LOG_ERROR("Failed to create event_base");
        return false;
    }
    
    // 设置监听
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    
    listener_ = evconnlistener_new_bind(base_, onAccept, this,
                                       LEV_OPT_REUSEABLE | LEV_OPT_CLOSE_ON_FREE,
                                       -1, (struct sockaddr*)&addr, sizeof(addr));
    
    if (!listener_) {
        LOG_ERROR("Failed to create listener");
        event_base_free(base_);
        return false;
    }
    
    LOG_INFO("DataServer started on port " + std::to_string(port));
    
    // 启动心跳定时器（每10秒检查一次）
    struct timeval heartbeatInterval;
    heartbeatInterval.tv_sec = 10;
    heartbeatInterval.tv_usec = 0;
    
    heartbeatTimer_ = event_new(base_, -1, EV_PERSIST, onHeartbeatTimer, this);
    if (heartbeatTimer_) {
        event_add(heartbeatTimer_, &heartbeatInterval);
        LOG_INFO("Heartbeat timer started (interval: 10s)");
    }
    
    // 运行事件循环
    event_base_dispatch(base_);
    
    return true;
}

void DataServer::stop() {
    LOG_INFO("Stopping DataServer...");
    
    // 停止心跳定时器
    if (heartbeatTimer_) {
        event_free(heartbeatTimer_);
        heartbeatTimer_ = nullptr;
    }
    
    if (listener_) {
        evconnlistener_free(listener_);
        listener_ = nullptr;
    }
    
    if (base_) {
        event_base_free(base_);
        base_ = nullptr;
    }
}

void DataServer::onAccept(evconnlistener* /*listener*/, evutil_socket_t fd,
                          struct sockaddr* addr, int /*socklen*/, void* ptr) {
    auto* server = static_cast<DataServer*>(ptr);
    
    LOG_INFO("New connection from " + 
             std::string(inet_ntoa(((sockaddr_in*)addr)->sin_addr)));
    
    struct bufferevent* bev = bufferevent_socket_new(server->base_, fd, BEV_OPT_CLOSE_ON_FREE);
    if (!bev) {
        LOG_ERROR("Failed to create bufferevent");
        close(fd);
        return;
    }
    
    bufferevent_setcb(bev, onRead, nullptr, onEvent, server);
    bufferevent_enable(bev, EV_READ | EV_WRITE);
}

void DataServer::onRead(struct bufferevent* bev, void* ptr) {
    auto* server = static_cast<DataServer*>(ptr);
    
    struct evbuffer* input = bufferevent_get_input(bev);
    size_t len = evbuffer_get_length(input);
    
    if (len == 0) {
        return;
    }
    
    std::vector<uint8_t> data(len);
    evbuffer_remove(input, data.data(), len);
    
    common::net::Packet packet;
    if (!packet.deserialize(data.data(), data.size())) {
        LOG_WARN("Failed to deserialize packet");
        return;
    }
    
    server->handleMessage(bev, packet);
}

void DataServer::onEvent(struct bufferevent* bev, short events, void* /*ptr*/) {
    if (events & BEV_EVENT_EOF) {
        LOG_INFO("Connection closed");
    } else if (events & BEV_EVENT_ERROR) {
        LOG_ERROR("Connection error");
    }
    
    bufferevent_free(bev);
}

void DataServer::handleMessage(struct bufferevent* bev, const common::net::Packet& packet) {
    auto messageId = static_cast<common::protocol::MessageId>(packet.getMessageId());
    
    switch (messageId) {
        case common::protocol::MessageId::QUERY_PROFILE:
            handleQueryProfile(bev, packet.getUid(), packet.getBody());
            break;
        case common::protocol::MessageId::UPDATE_STATS:
            handleUpdateStats(bev, packet.getUid(), packet.getBody());
            break;
        case common::protocol::MessageId::HEARTBEAT:
            handleHeartbeat(bev, packet.getUid(), packet.getBody());
            break;
        default:
            LOG_WARN("Unknown message ID: " + std::to_string(packet.getMessageId()));
            break;
    }
}

void DataServer::handleQueryProfile(struct bufferevent* bev, uint64_t uid, const std::string& body) {
    try {
        json req = json::parse(body);
        uint64_t queryUid = req.value("uid", uid);
        
        // 先尝试从Redis缓存获取
        std::string cacheKey = "profile:" + std::to_string(queryUid);
        auto redisConn = common::cache::RedisConnectionPool::getInstance().getConnection();
        std::string cachedData;
        if (redisConn) {
            redisReply* reply = redisConn->executeCommand("GET %s", cacheKey.c_str());
            if (reply && reply->type == REDIS_REPLY_STRING) {
                cachedData = std::string(reply->str, reply->len);
            }
            if (reply) {
                freeReplyObject(reply);
            }
            common::cache::RedisConnectionPool::getInstance().releaseConnection(redisConn);
        }
        
        if (!cachedData.empty()) {
            // 缓存命中
            json resp;
            resp["code"] = 0;
            resp["message"] = "Success";
            resp["data"] = json::parse(cachedData);
            
            sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::PROFILE_RESPONSE),
                        uid, resp.dump());
            return;
        }
        
        // 从数据库查询
        auto conn = common::db::MySqlConnectionPool::getInstance().getConnection();
        if (!conn) {
            sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::PROFILE_RESPONSE),
                        uid, R"({"code":6,"message":"Database error"})");
            return;
        }
        
        try {
            auto res = conn->executeQuery(
                "SELECT u.username, u.email, p.nickname, p.level, p.exp, "
                "p.wins, p.losses, p.kills, p.deaths, p.rank_score "
                "FROM users u JOIN user_profiles p ON u.uid = p.uid WHERE u.uid = ?",
                queryUid
            );
            
            json resp;
            if (res->next()) {
                resp["code"] = 0;
                resp["message"] = "Success";
                
                json profile;
                profile["uid"] = queryUid;
                profile["username"] = res->getString("username");
                profile["email"] = res->getString("email");
                profile["nickname"] = res->getString("nickname");
                profile["level"] = res->getInt("level");
                profile["exp"] = res->getInt("exp");
                profile["wins"] = res->getInt("wins");
                profile["losses"] = res->getInt("losses");
                profile["kills"] = res->getInt("kills");
                profile["deaths"] = res->getInt("deaths");
                profile["rank_score"] = res->getInt("rank_score");
                
                resp["data"] = profile;
                
                // 缓存到Redis（5分钟）
                auto redisConn2 = common::cache::RedisConnectionPool::getInstance().getConnection();
                if (redisConn2) {
                    redisReply* reply = redisConn2->executeCommand("SETEX %s 300 %s", 
                                                                  cacheKey.c_str(), 
                                                                  profile.dump().c_str());
                    if (reply) {
                        freeReplyObject(reply);
                    }
                    common::cache::RedisConnectionPool::getInstance().releaseConnection(redisConn2);
                }
            } else {
                resp["code"] = 3;
                resp["message"] = "User not found";
            }
            
            common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
            
            sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::PROFILE_RESPONSE),
                        uid, resp.dump());
        } catch (const std::exception& e) {
            common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
            throw;
        }
    } catch (const std::exception& e) {
        LOG_ERROR("Query profile error: " + std::string(e.what()));
        sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::PROFILE_RESPONSE),
                    uid, R"({"code":6,"message":"Server error"})");
    }
}

void DataServer::handleUpdateStats(struct bufferevent* bev, uint64_t uid, const std::string& body) {
    try {
        json req = json::parse(body);
        uint64_t playerUid = req.value("uid", 0);
        bool isWinner = req.value("is_winner", false);
        int kills = req.value("kills", 0);
        int deaths = req.value("deaths", 0);
        
        if (playerUid == 0) {
            sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::UPDATE_STATS),
                        uid, R"({"code":2,"message":"Invalid parameters"})");
            return;
        }
        
        auto conn = common::db::MySqlConnectionPool::getInstance().getConnection();
        if (!conn) {
            sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::UPDATE_STATS),
                        uid, R"({"code":6,"message":"Database error"})");
            return;
        }
        
        // 更新玩家统计
        try {
            conn->executeUpdate(
                "UPDATE user_profiles SET "
                "wins = wins + ?, "
                "losses = losses + ?, "
                "kills = kills + ?, "
                "deaths = deaths + ?, "
                "exp = exp + ?, "
                "rank_score = rank_score + ? "
                "WHERE uid = ?",
                isWinner ? 1 : 0,
                isWinner ? 0 : 1,
                kills,
                deaths,
                isWinner ? 50 : 20,
                isWinner ? 25 : -10,
                playerUid
            );
        } catch (...) {
            common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
            throw;
        }
        
        // 清除缓存
        std::string cacheKey = "profile:" + std::to_string(playerUid);
        auto redisConn = common::cache::RedisConnectionPool::getInstance().getConnection();
        if (redisConn) {
            redisReply* reply = redisConn->executeCommand("DEL %s", cacheKey.c_str());
            if (reply) {
                freeReplyObject(reply);
            }
            common::cache::RedisConnectionPool::getInstance().releaseConnection(redisConn);
        }
        
        common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
        
        json resp;
        resp["code"] = 0;
        resp["message"] = "Stats updated";
        
        sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::UPDATE_STATS),
                    uid, resp.dump());
        
        LOG_INFO("Updated stats for user " + std::to_string(playerUid));
        
    } catch (const std::exception& e) {
        LOG_ERROR("Update stats error: " + std::string(e.what()));
        sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::UPDATE_STATS),
                    uid, R"({"code":6,"message":"Server error"})");
    }
}

void DataServer::handleHeartbeat(struct bufferevent* bev, uint64_t uid, const std::string& /*body*/) {
    // 心跳响应，保持连接活跃
    LOG_DEBUG("Heartbeat received from user " + std::to_string(uid));
    
    json resp;
    resp["code"] = 0;
    resp["message"] = "pong";
    
    sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::HEARTBEAT),
                uid, resp.dump());
}

void DataServer::sendResponse(struct bufferevent* bev, uint32_t messageId, uint64_t uid,
                              const std::string& body) {
    if (!bev) {
        return;
    }
    
    common::net::Packet packet(messageId, uid, body);
    auto data = packet.serialize();
    
    evbuffer* output = bufferevent_get_output(bev);
    evbuffer_add(output, data.data(), data.size());
}

void DataServer::handleHeartbeat(struct bufferevent* bev, uint64_t uid, const std::string& /*body*/) {
    // 回复心跳ACK
    sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::HEARTBEAT_ACK),
                uid, R"({"code":0,"message":"pong"})");
    
    LOG_DEBUG("Heartbeat from user " + std::to_string(uid));
}

void DataServer::onHeartbeatTimer(evutil_socket_t /*fd*/, short /*events*/, void* ptr) {
    auto* server = static_cast<DataServer*>(ptr);
    server->checkHeartbeats();
}

void DataServer::checkHeartbeats() {
    // 打印DataServer统计信息
    LOG_DEBUG("DataServer heartbeat check");
}

} // namespace data
