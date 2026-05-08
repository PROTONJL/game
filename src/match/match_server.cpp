#include "match_server.h"
#include "../common/log/logger.h"
#include "../common/protocol/message_id.h"
#include "../common/utils/token.h"
#include "../common/db/resource_manager.h"
#include <event2/buffer.h>
#include <nlohmann/json.hpp>
#include <mysql_connection.h>
#include <cppconn/prepared_statement.h>
#include <arpa/inet.h>
#include <cstring>

using json = nlohmann::json;

namespace match {

MatchServer::MatchServer() : base_(nullptr), listener_(nullptr), running_(false) {
}

MatchServer::~MatchServer() {
    stop();
}

bool MatchServer::start(uint16_t port) {
    LOG_INFO("Starting MatchServer...");
    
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
    
    LOG_INFO("MatchServer started on port " + std::to_string(port));
    
    // 启动心跳定时器（每10秒检查一次）
    struct timeval heartbeatInterval;
    heartbeatInterval.tv_sec = 10;
    heartbeatInterval.tv_usec = 0;
    
    heartbeatTimer_ = event_new(base_, -1, EV_PERSIST, onHeartbeatTimer, this);
    if (heartbeatTimer_) {
        event_add(heartbeatTimer_, &heartbeatInterval);
        LOG_INFO("Heartbeat timer started (interval: 10s)");
    }
    
    // 启动匹配线程
    running_ = true;
    matchThread_ = std::thread(&MatchServer::matchThreadFunc, this);
    
    // 运行事件循环
    event_base_dispatch(base_);
    
    return true;
}

void MatchServer::stop() {
    LOG_INFO("Stopping MatchServer...");
    
    // 停止心跳定时器
    if (heartbeatTimer_) {
        event_free(heartbeatTimer_);
        heartbeatTimer_ = nullptr;
    }
    
    running_ = false;
    
    if (matchThread_.joinable()) {
        matchThread_.join();
    }
    
    if (listener_) {
        evconnlistener_free(listener_);
        listener_ = nullptr;
    }
    
    if (base_) {
        event_base_free(base_);
        base_ = nullptr;
    }
    
    std::lock_guard<std::mutex> lock(queueMutex_);
    matchQueue_ = std::queue<MatchPlayer>();
    waitingPlayers_.clear();
}

void MatchServer::onAccept(evconnlistener* /*listener*/, evutil_socket_t fd,
                          struct sockaddr* addr, int /*socklen*/, void* ptr) {
    auto* server = static_cast<MatchServer*>(ptr);
    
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

void MatchServer::onRead(struct bufferevent* bev, void* ptr) {
    auto* server = static_cast<MatchServer*>(ptr);
    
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

void MatchServer::onEvent(struct bufferevent* bev, short events, void* /*ptr*/) {
    
    if (events & BEV_EVENT_EOF) {
        LOG_INFO("Connection closed");
    } else if (events & BEV_EVENT_ERROR) {
        LOG_ERROR("Connection error");
    }
    
    bufferevent_free(bev);
}

void MatchServer::handleMessage(struct bufferevent* bev, const common::net::Packet& packet) {
    auto messageId = static_cast<common::protocol::MessageId>(packet.getMessageId());
    
    switch (messageId) {
        case common::protocol::MessageId::MATCH_REQUEST:
            handleMatchRequest(bev, packet.getUid(), packet.getBody());
            break;
        case common::protocol::MessageId::MATCH_CANCEL:
            handleMatchCancel(bev, packet.getUid(), packet.getBody());
            break;
        case common::protocol::MessageId::HEARTBEAT:
            handleHeartbeat(bev, packet.getUid(), packet.getBody());
            break;
        default:
            LOG_WARN("Unknown message ID: " + std::to_string(packet.getMessageId()));
            break;
    }
}

void MatchServer::handleMatchRequest(struct bufferevent* bev, uint64_t uid, const std::string& /*body*/) {
    try {
        // 获取玩家分数
        int rankScore = 1000; // 默认分数
        
        auto conn = common::db::MySqlConnectionPool::getInstance().getConnection();
        if (conn) {
            try {
                auto res = conn->executeQuery(
                    "SELECT rank_score FROM user_profiles WHERE uid = ?",
                    uid
                );
                
                if (res->next()) {
                    rankScore = res->getInt("rank_score");
                }
            } catch (...) {
                common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
                throw;
            }
            common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
        }
        
        // 添加到匹配队列
        MatchPlayer player;
        player.uid = uid;
        player.rankScore = rankScore;
        player.joinTime = std::chrono::steady_clock::now();
        player.bev = bev;
        
        std::lock_guard<std::mutex> lock(queueMutex_);
        matchQueue_.push(player);
        waitingPlayers_[uid] = player;
        
        LOG_INFO("Player " + std::to_string(uid) + " joined match queue with score " + 
                std::to_string(rankScore));
        
        // 发送匹配中响应
        json resp;
        resp["code"] = 0;
        resp["message"] = "Matching...";
        
        sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::MATCH_RESPONSE),
                    uid, resp.dump());
        
    } catch (const std::exception& e) {
        LOG_ERROR("Match request error: " + std::string(e.what()));
    }
}

void MatchServer::handleMatchCancel(struct bufferevent* bev, uint64_t uid, const std::string& /*body*/) {
    std::lock_guard<std::mutex> lock(queueMutex_);
    
    // 从等待列表中移除
    auto it = waitingPlayers_.find(uid);
    if (it != waitingPlayers_.end()) {
        waitingPlayers_.erase(it);
        LOG_INFO("Player " + std::to_string(uid) + " cancelled match");
    }
    
    json resp;
    resp["code"] = 0;
    resp["message"] = "Match cancelled";
    
    sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::MATCH_RESPONSE),
                uid, resp.dump());
}

void MatchServer::handleHeartbeat(struct bufferevent* bev, uint64_t uid, const std::string& /*body*/) {
    // 心跳响应，保持连接活跃
    LOG_DEBUG("Heartbeat received from user " + std::to_string(uid));
    
    json resp;
    resp["code"] = 0;
    resp["message"] = "pong";
    
    sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::HEARTBEAT),
                uid, resp.dump());
}

void MatchServer::matchThreadFunc() {
    LOG_INFO("Match thread started");
    
    while (running_) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        
        try {
            if (tryMatchPlayers()) {
                LOG_DEBUG("Players matched successfully");
            }
        } catch (const std::exception& e) {
            LOG_ERROR("Match error: " + std::string(e.what()));
        }
    }
    
    LOG_INFO("Match thread stopped");
}

bool MatchServer::tryMatchPlayers() {
    std::lock_guard<std::mutex> lock(queueMutex_);
    
    if (matchQueue_.size() < 2) {
        return false;
    }
    
    // 取出两个玩家进行匹配
    MatchPlayer player1 = matchQueue_.front();
    matchQueue_.pop();
    
    MatchPlayer player2 = matchQueue_.front();
    matchQueue_.pop();
    
    // 检查玩家是否还在等待
    if (waitingPlayers_.find(player1.uid) == waitingPlayers_.end() ||
        waitingPlayers_.find(player2.uid) == waitingPlayers_.end()) {
        return false;
    }
    
    LOG_INFO("Matched players: " + std::to_string(player1.uid) + " vs " + 
            std::to_string(player2.uid));
    
    // 创建房间（在移除之前发送消息）
    createRoom(player1, player2);
    
    // 移除等待列表
    waitingPlayers_.erase(player1.uid);
    waitingPlayers_.erase(player2.uid);
    
    return true;
}

void MatchServer::createRoom(const MatchPlayer& player1, const MatchPlayer& player2) {
    try {
        // 生成房间ID
        std::string roomId = common::utils::UuidGenerator::generateUuid();
        
        // 保存房间到数据库
        auto conn = common::db::MySqlConnectionPool::getInstance().getConnection();
        if (conn) {
            try {
                conn->executeUpdate(
                    "INSERT INTO rooms (room_id, player1_uid, player2_uid, status) VALUES (?, ?, ?, 1)",
                    roomId, player1.uid, player2.uid
                );
            } catch (...) {
                common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
                throw;
            }
            common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
        }
        
        // 通知两个玩家房间已分配
        json resp;
        resp["code"] = 0;
        resp["message"] = "Match found";
        resp["room_id"] = roomId;
        resp["player1_uid"] = player1.uid;
        resp["player2_uid"] = player2.uid;
        resp["logic_server_host"] = "127.0.0.1"; // TODO: 从配置读取
        resp["logic_server_port"] = 8085;
        
        std::string respStr = resp.dump();
        
        // 发送给player1
        if (player1.bev) {
            sendResponse(player1.bev, 
                        static_cast<uint32_t>(common::protocol::MessageId::ROOM_ASSIGNED),
                        player1.uid, respStr);
        }
        
        // 发送给player2
        if (player2.bev) {
            sendResponse(player2.bev,
                        static_cast<uint32_t>(common::protocol::MessageId::ROOM_ASSIGNED),
                        player2.uid, respStr);
        }
        
        LOG_INFO("Room created: " + roomId);
        
    } catch (const std::exception& e) {
        LOG_ERROR("Create room error: " + std::string(e.what()));
    }
}

void MatchServer::sendResponse(struct bufferevent* bev, uint32_t messageId, uint64_t uid,
                              const std::string& body) {
    if (!bev) {
        return;
    }
    
    common::net::Packet packet(messageId, uid, body);
    auto data = packet.serialize();
    
    evbuffer* output = bufferevent_get_output(bev);
    evbuffer_add(output, data.data(), data.size());
}

void MatchServer::handleHeartbeat(struct bufferevent* bev, uint64_t uid, const std::string& /*body*/) {
    // 回复心跳ACK
    sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::HEARTBEAT_ACK),
                uid, R"({"code":0,"message":"pong"})");
    
    LOG_DEBUG("Heartbeat from user " + std::to_string(uid));
}

void MatchServer::onHeartbeatTimer(evutil_socket_t /*fd*/, short /*events*/, void* ptr) {
    auto* server = static_cast<MatchServer*>(ptr);
    server->checkHeartbeats();
}

void MatchServer::checkHeartbeats() {
    std::lock_guard<std::mutex> lock(queueMutex_);
    // 打印匹配队列统计
    LOG_DEBUG("MatchServer queue size: " + std::to_string(matchQueue_.size()) + 
              ", waiting players: " + std::to_string(waitingPlayers_.size()));
}

} // namespace match
