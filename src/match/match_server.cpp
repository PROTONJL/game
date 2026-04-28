#include "match_server.h"
#include "../common/log/logger.h"
#include "../common/protocol/message_id.h"
#include "../common/utils/token.h"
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
    
    // 启动匹配线程
    running_ = true;
    matchThread_ = std::thread(&MatchServer::matchThreadFunc, this);
    
    // 运行事件循环
    event_base_dispatch(base_);
    
    return true;
}

void MatchServer::stop() {
    LOG_INFO("Stopping MatchServer...");
    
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

void MatchServer::onAccept(evconnlistener* listener, evutil_socket_t fd,
                          struct sockaddr* addr, int socklen, void* ptr) {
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

void MatchServer::onEvent(struct bufferevent* bev, short events, void* ptr) {
    auto* server = static_cast<MatchServer*>(ptr);
    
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
        default:
            LOG_WARN("Unknown message ID: " + std::to_string(packet.getMessageId()));
            break;
    }
}

void MatchServer::handleMatchRequest(struct bufferevent* bev, uint64_t uid, const std::string& body) {
    try {
        // 获取玩家分数
        int rankScore = 1000; // 默认分数
        
        auto conn = common::db::MySqlConnectionPool::getInstance().getConnection();
        if (conn) {
            sql::PreparedStatement* pstmt = conn->getConnection()->prepareStatement(
                "SELECT rank_score FROM user_profiles WHERE uid = ?");
            pstmt->setUInt64(1, uid);
            sql::ResultSet* res = pstmt->executeQuery();
            
            if (res->next()) {
                rankScore = res->getInt("rank_score");
            }
            
            delete res;
            delete pstmt;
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

void MatchServer::handleMatchCancel(struct bufferevent* bev, uint64_t uid, const std::string& body) {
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
    
    // 移除等待列表
    waitingPlayers_.erase(player1.uid);
    waitingPlayers_.erase(player2.uid);
    
    LOG_INFO("Matched players: " + std::to_string(player1.uid) + " vs " + 
            std::to_string(player2.uid));
    
    // 创建房间
    createRoom(player1.uid, player2.uid);
    
    return true;
}

void MatchServer::createRoom(uint64_t player1, uint64_t player2) {
    try {
        // 生成房间ID
        std::string roomId = common::utils::UuidGenerator::generateUuid();
        
        // 保存房间到数据库
        auto conn = common::db::MySqlConnectionPool::getInstance().getConnection();
        if (conn) {
            sql::PreparedStatement* pstmt = conn->getConnection()->prepareStatement(
                "INSERT INTO rooms (room_id, player1_uid, player2_uid, status) VALUES (?, ?, ?, 1)");
            pstmt->setString(1, roomId);
            pstmt->setUInt64(2, player1);
            pstmt->setUInt64(3, player2);
            pstmt->executeUpdate();
            
            delete pstmt;
            common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
        }
        
        // 通知两个玩家房间已分配
        json resp;
        resp["code"] = 0;
        resp["message"] = "Match found";
        resp["room_id"] = roomId;
        resp["player1_uid"] = player1;
        resp["player2_uid"] = player2;
        resp["logic_server_host"] = "127.0.0.1"; // TODO: 从配置读取
        resp["logic_server_port"] = 8085;
        
        std::string respStr = resp.dump();
        
        // 发送给player1
        auto it1 = waitingPlayers_.find(player1);
        if (it1 != waitingPlayers_.end() && it1->second.bev) {
            sendResponse(it1->second.bev, 
                        static_cast<uint32_t>(common::protocol::MessageId::ROOM_ASSIGNED),
                        player1, respStr);
        }
        
        // 发送给player2
        auto it2 = waitingPlayers_.find(player2);
        if (it2 != waitingPlayers_.end() && it2->second.bev) {
            sendResponse(it2->second.bev,
                        static_cast<uint32_t>(common::protocol::MessageId::ROOM_ASSIGNED),
                        player2, respStr);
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

} // namespace match
