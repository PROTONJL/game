#include "login_server.h"
#include "../common/log/logger.h"
#include "../common/protocol/message_id.h"
#include "../common/utils/token.h"
#include "../common/security/password_hasher.h"
#include "../common/db/resource_manager.h"
#include <event2/buffer.h>
#include <nlohmann/json.hpp>
#include <mysql_connection.h>
#include <cppconn/prepared_statement.h>
#include <cppconn/resultset.h>
#include <arpa/inet.h>
#include <cstring>

using json = nlohmann::json;

namespace login {

LoginServer::LoginServer() : base_(nullptr), listener_(nullptr) {
}

LoginServer::~LoginServer() {
    stop();
}

bool LoginServer::start(uint16_t port) {
    LOG_INFO("Starting LoginServer...");
    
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
    
    LOG_INFO("LoginServer started on port " + std::to_string(port));
    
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

void LoginServer::stop() {
    LOG_INFO("Stopping LoginServer...");
    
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
    
    onlineUsers_.clear();
}

void LoginServer::onAccept(evconnlistener* /*listener*/, evutil_socket_t fd,
                          struct sockaddr* addr, int /*socklen*/, void* ptr) {
    auto* server = static_cast<LoginServer*>(ptr);
    
    LOG_INFO("New connection from " + 
             std::string(inet_ntoa(((sockaddr_in*)addr)->sin_addr)));
    
    // 创建bufferevent
    struct bufferevent* bev = bufferevent_socket_new(server->base_, fd, BEV_OPT_CLOSE_ON_FREE);
    if (!bev) {
        LOG_ERROR("Failed to create bufferevent");
        close(fd);
        return;
    }
    
    // 设置回调
    bufferevent_setcb(bev, onRead, nullptr, onEvent, server);
    bufferevent_enable(bev, EV_READ | EV_WRITE);
}

void LoginServer::onRead(struct bufferevent* bev, void* ptr) {
    auto* server = static_cast<LoginServer*>(ptr);
    
    struct evbuffer* input = bufferevent_get_input(bev);
    size_t len = evbuffer_get_length(input);
    
    if (len == 0) {
        return;
    }
    
    // 读取数据
    std::vector<uint8_t> data(len);
    evbuffer_remove(input, data.data(), len);
    
    // 解析消息包
    common::net::Packet packet;
    if (!packet.deserialize(data.data(), data.size())) {
        LOG_WARN("Failed to deserialize packet");
        return;
    }
    
    // 处理消息
    server->handleMessage(bev, packet);
}

void LoginServer::onEvent(struct bufferevent* bev, short events, void* ptr) {
    auto* server = static_cast<LoginServer*>(ptr);
    
    if (events & BEV_EVENT_EOF) {
        LOG_INFO("Connection closed");
    } else if (events & BEV_EVENT_ERROR) {
        LOG_ERROR("Connection error");
    }
    
    // 从在线用户中移除
    for (auto it = server->onlineUsers_.begin(); it != server->onlineUsers_.end();) {
        if (it->second == bev) {
            LOG_INFO("User " + std::to_string(it->first) + " disconnected");
            it = server->onlineUsers_.erase(it);
        } else {
            ++it;
        }
    }
    
    bufferevent_free(bev);
}

void LoginServer::handleMessage(struct bufferevent* bev, const common::net::Packet& packet) {
    auto messageId = static_cast<common::protocol::MessageId>(packet.getMessageId());
    
    switch (messageId) {
        case common::protocol::MessageId::LOGIN_REQUEST:
            handleLogin(bev, packet.getUid(), packet.getBody());
            break;
        case common::protocol::MessageId::REGISTER_REQUEST:
            handleRegister(bev, packet.getUid(), packet.getBody());
            break;
        case common::protocol::MessageId::LOGOUT_REQUEST:
            handleLogout(bev, packet.getUid(), packet.getBody());
            break;
        case common::protocol::MessageId::HEARTBEAT:
            handleHeartbeat(bev, packet.getUid(), packet.getBody());
            break;
        default:
            LOG_WARN("Unknown message ID: " + std::to_string(packet.getMessageId()));
            break;
    }
}

void LoginServer::handleLogin(struct bufferevent* bev, uint64_t uid, const std::string& body) {
    try {
        json req = json::parse(body);
        std::string username = req.value("username", "");
        std::string password = req.value("password", "");
        
        if (username.empty() || password.empty()) {
            sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::LOGIN_RESPONSE),
                        uid, R"({"code":2,"message":"Invalid parameters"})");
            return;
        }
        
        // 查询数据库验证用户
        auto conn = common::db::MySqlConnectionPool::getInstance().getConnection();
        if (!conn) {
            sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::LOGIN_RESPONSE),
                        uid, R"({"code":6,"message":"Database error"})");
            return;
        }
        
        try {
            auto res = conn->executeQuery(
                "SELECT uid, password_hash FROM users WHERE username = ? AND status = 1",
                username
            );
            
            json resp;
            if (res->next()) {
                uint64_t dbUid = res->getUInt64("uid");
                std::string passwordHash = res->getString("password_hash");
                
                // 使用bcrypt验证密码
                bool passwordValid = common::security::PasswordHasher::verifyPassword(password, passwordHash);
                
                if (passwordValid) {
                    // 生成Token
                    std::string token = common::utils::TokenManager::generateToken(dbUid);
                    
                    // 保存Token到Redis
                    common::cache::RedisClient::getInstance().set(
                        "token:" + token, std::to_string(dbUid), 86400); // 24小时过期
                    
                    // 更新最后登录时间
                    conn->executeUpdate("UPDATE users SET last_login = NOW() WHERE uid = ?", dbUid);
                    
                    // 添加到在线用户
                    onlineUsers_[dbUid] = bev;
                    
                    resp["code"] = 0;
                    resp["message"] = "Success";
                    resp["uid"] = dbUid;
                    resp["token"] = token;
                    
                    LOG_INFO("User " + username + " logged in successfully");
                } else {
                    resp["code"] = 1;
                    resp["message"] = "Invalid password";
                }
            } else {
                resp["code"] = 3;
                resp["message"] = "User not found";
            }
            
            sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::LOGIN_RESPONSE),
                        uid, resp.dump());
            
            common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
        } catch (...) {
            common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
            throw;
        }
        
    } catch (const std::exception& e) {
        LOG_ERROR("Login error: " + std::string(e.what()));
        sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::LOGIN_RESPONSE),
                    uid, R"({"code":6,"message":"Server error"})");
    }
}

void LoginServer::handleRegister(struct bufferevent* bev, uint64_t uid, const std::string& body) {
    try {
        json req = json::parse(body);
        std::string username = req.value("username", "");
        std::string password = req.value("password", "");
        std::string email = req.value("email", "");
        
        if (username.empty() || password.empty()) {
            sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::REGISTER_RESPONSE),
                        uid, R"({"code":2,"message":"Invalid parameters"})");
            return;
        }
        
        // 插入数据库
        auto conn = common::db::MySqlConnectionPool::getInstance().getConnection();
        if (!conn) {
            sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::REGISTER_RESPONSE),
                        uid, R"({"code":6,"message":"Database error"})");
            return;
        }
        
        // 检查用户名是否已存在
        try {
            auto res = conn->executeQuery(
                "SELECT COUNT(*) as cnt FROM users WHERE username = ?",
                username
            );
            
            if (res->next() && res->getInt("cnt") > 0) {
                common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
                
                sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::REGISTER_RESPONSE),
                            uid, R"({"code":4,"message":"Username already exists"})");
                return;
            }
        } catch (...) {
            common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
            throw;
        }
        
        // 插入新用户
        try {
            // 使用bcrypt哈希密码
            std::string passwordHash = common::security::PasswordHasher::hashPassword(password);
            if (passwordHash.empty()) {
                LOG_ERROR("Failed to hash password for user: " + username);
                common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
                
                sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::REGISTER_RESPONSE),
                            uid, R"({"code":6,"message":"Server error"})");
                return;
            }
            
            conn->executeUpdate(
                "INSERT INTO users (username, password_hash, email) VALUES (?, ?, ?)",
                username, passwordHash, email
            );
        } catch (...) {
            common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
            throw;
        }
        
        // 获取最后插入的ID
        uint64_t newUid = 0;
        try {
            auto idRes = conn->executeQuery("SELECT LAST_INSERT_ID() as id");
            if (idRes->next()) {
                newUid = idRes->getUInt64("id");
            }
            
            // 创建用户资料
            conn->executeUpdate(
                "INSERT INTO user_profiles (uid, nickname) VALUES (?, ?)",
                newUid, username
            );
        } catch (...) {
            common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
            throw;
        }
        
        common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
        
        json resp;
        resp["code"] = 0;
        resp["message"] = "Success";
        resp["uid"] = newUid;
        
        sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::REGISTER_RESPONSE),
                    uid, resp.dump());
        
        LOG_INFO("User " + username + " registered successfully with uid: " + std::to_string(newUid));
        
    } catch (const std::exception& e) {
        LOG_ERROR("Register error: " + std::string(e.what()));
        sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::REGISTER_RESPONSE),
                    uid, R"({"code":6,"message":"Server error"})");
    }
}

void LoginServer::handleLogout(struct bufferevent* bev, uint64_t uid, const std::string& /*body*/) {
    // 从在线用户中移除
    auto it = onlineUsers_.find(uid);
    if (it != onlineUsers_.end()) {
        onlineUsers_.erase(it);
    }
    
    json resp;
    resp["code"] = 0;
    resp["message"] = "Success";
    
    sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::LOGIN_RESPONSE),
                uid, resp.dump());
    
    LOG_INFO("User " + std::to_string(uid) + " logged out");
}

void LoginServer::handleHeartbeat(struct bufferevent* bev, uint64_t uid, const std::string& /*body*/) {
    // 心跳响应，保持连接活跃
    LOG_DEBUG("Heartbeat received from user " + std::to_string(uid));
    
    json resp;
    resp["code"] = 0;
    resp["message"] = "pong";
    
    sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::HEARTBEAT),
                uid, resp.dump());
}

void LoginServer::sendResponse(struct bufferevent* bev, uint32_t messageId, uint64_t uid,
                              const std::string& body) {
    if (!bev) {
        return;
    }
    
    common::net::Packet packet(messageId, uid, body);
    auto data = packet.serialize();
    
    evbuffer* output = bufferevent_get_output(bev);
    evbuffer_add(output, data.data(), data.size());
}

void LoginServer::handleHeartbeat(struct bufferevent* bev, uint64_t uid, const std::string& /*body*/) {
    // 回复心跳ACK
    sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::HEARTBEAT_ACK),
                uid, R"({"code":0,"message":"pong"})");
    
    LOG_DEBUG("Heartbeat from user " + std::to_string(uid));
}

void LoginServer::onHeartbeatTimer(evutil_socket_t /*fd*/, short /*events*/, void* ptr) {
    auto* server = static_cast<LoginServer*>(ptr);
    server->checkHeartbeats();
}

void LoginServer::checkHeartbeats() {
    // 打印在线用户统计
    LOG_DEBUG("LoginServer online users: " + std::to_string(onlineUsers_.size()));
}

} // namespace login
