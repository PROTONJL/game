#include "logic_server.h"
#include "../common/log/logger.h"
#include "../common/protocol/message_id.h"
#include "../common/db/resource_manager.h"
#include <event2/buffer.h>
#include <nlohmann/json.hpp>
#include <mysql_connection.h>
#include <cppconn/prepared_statement.h>
#include <arpa/inet.h>
#include <cstring>

using json = nlohmann::json;

namespace logic {

LogicServer::LogicServer() : base_(nullptr), tcpListener_(nullptr), 
                             udpSocket_(-1), udpEvent_(nullptr), running_(false) {
}

LogicServer::~LogicServer() {
    stop();
}

bool LogicServer::start(uint16_t tcpPort, uint16_t udpPort) {
    LOG_INFO("Starting LogicServer...");
    
    // 创建event_base
    base_ = event_base_new();
    if (!base_) {
        LOG_ERROR("Failed to create event_base");
        return false;
    }
    
    // 设置TCP监听
    struct sockaddr_in tcpAddr;
    memset(&tcpAddr, 0, sizeof(tcpAddr));
    tcpAddr.sin_family = AF_INET;
    tcpAddr.sin_port = htons(tcpPort);
    tcpAddr.sin_addr.s_addr = htonl(INADDR_ANY);
    
    tcpListener_ = evconnlistener_new_bind(base_, onTcpAccept, this,
                                           LEV_OPT_REUSEABLE | LEV_OPT_CLOSE_ON_FREE,
                                           -1, (struct sockaddr*)&tcpAddr, sizeof(tcpAddr));
    
    if (!tcpListener_) {
        LOG_ERROR("Failed to create TCP listener");
        event_base_free(base_);
        return false;
    }
    
    LOG_INFO("TCP listener started on port " + std::to_string(tcpPort));
    
    // 设置UDP socket
    udpSocket_ = socket(AF_INET, SOCK_DGRAM, 0);
    if (udpSocket_ < 0) {
        LOG_ERROR("Failed to create UDP socket");
        evconnlistener_free(tcpListener_);
        event_base_free(base_);
        return false;
    }
    
    evutil_make_socket_nonblocking(udpSocket_);
    
    struct sockaddr_in udpAddr;
    memset(&udpAddr, 0, sizeof(udpAddr));
    udpAddr.sin_family = AF_INET;
    udpAddr.sin_port = htons(udpPort);
    udpAddr.sin_addr.s_addr = htonl(INADDR_ANY);
    
    if (bind(udpSocket_, (struct sockaddr*)&udpAddr, sizeof(udpAddr)) < 0) {
        LOG_ERROR("Failed to bind UDP socket");
        close(udpSocket_);
        evconnlistener_free(tcpListener_);
        event_base_free(base_);
        return false;
    }
    
    // 创建UDP事件
    udpEvent_ = event_new(base_, udpSocket_, EV_READ | EV_PERSIST, onUdpRead, this);
    event_add(udpEvent_, nullptr);
    
    LOG_INFO("UDP listener started on port " + std::to_string(udpPort));
    
    // 启动游戏循环线程
    running_ = true;
    gameThread_ = std::thread(&LogicServer::gameLoop, this);
    
    // 运行事件循环
    event_base_dispatch(base_);
    
    return true;
}

void LogicServer::stop() {
    LOG_INFO("Stopping LogicServer...");
    
    running_ = false;
    
    if (gameThread_.joinable()) {
        gameThread_.join();
    }
    
    if (udpEvent_) {
        event_free(udpEvent_);
        udpEvent_ = nullptr;
    }
    
    if (udpSocket_ >= 0) {
        close(udpSocket_);
        udpSocket_ = -1;
    }
    
    if (tcpListener_) {
        evconnlistener_free(tcpListener_);
        tcpListener_ = nullptr;
    }
    
    if (base_) {
        event_base_free(base_);
        base_ = nullptr;
    }
    
    rooms_.clear();
    uidToBev_.clear();
}

void LogicServer::onTcpAccept(evconnlistener* listener, evutil_socket_t fd,
                              struct sockaddr* addr, int socklen, void* ptr) {
    auto* server = static_cast<LogicServer*>(ptr);
    
    LOG_INFO("New TCP connection from " + 
             std::string(inet_ntoa(((sockaddr_in*)addr)->sin_addr)));
    
    struct bufferevent* bev = bufferevent_socket_new(server->base_, fd, BEV_OPT_CLOSE_ON_FREE);
    if (!bev) {
        LOG_ERROR("Failed to create bufferevent");
        close(fd);
        return;
    }
    
    bufferevent_setcb(bev, onTcpRead, nullptr, onTcpEvent, server);
    bufferevent_enable(bev, EV_READ | EV_WRITE);
}

void LogicServer::onTcpRead(struct bufferevent* bev, void* ptr) {
    auto* server = static_cast<LogicServer*>(ptr);
    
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
    
    server->handleTcpMessage(bev, packet);
}

void LogicServer::onTcpEvent(struct bufferevent* bev, short events, void* ptr) {
    auto* server = static_cast<LogicServer*>(ptr);
    
    if (events & BEV_EVENT_EOF) {
        LOG_INFO("TCP connection closed");
    } else if (events & BEV_EVENT_ERROR) {
        LOG_ERROR("TCP connection error");
    }
    
    // 清理uidToBev_映射
    {
        std::lock_guard<std::mutex> lock(server->uidToBevMutex_);
        for (auto it = server->uidToBev_.begin(); it != server->uidToBev_.end(); ) {
            if (it->second == bev) {
                it = server->uidToBev_.erase(it);
                LOG_DEBUG("Removed uid from uidToBev mapping");
            } else {
                ++it;
            }
        }
    }
    
    bufferevent_free(bev);
}

void LogicServer::onUdpRead(evutil_socket_t fd, short events, void* ptr) {
    auto* server = static_cast<LogicServer*>(ptr);
    
    sockaddr_in clientAddr;
    socklen_t addrLen = sizeof(clientAddr);
    
    std::vector<uint8_t> data(1024);
    ssize_t len = recvfrom(fd, data.data(), data.size(), 0,
                          (struct sockaddr*)&clientAddr, &addrLen);
    
    if (len > 0) {
        data.resize(len);
        server->handleUdpFrame(clientAddr, data);
    }
}

void LogicServer::handleTcpMessage(struct bufferevent* bev, const common::net::Packet& packet) {
    auto messageId = static_cast<common::protocol::MessageId>(packet.getMessageId());
    
    switch (messageId) {
        case common::protocol::MessageId::GAME_START: {
            // 游戏开始
            json req = json::parse(packet.getBody());
            std::string roomId = req.value("room_id", "");
            
            std::lock_guard<std::mutex> lock(roomsMutex_);
            
            GameRoom room;
            room.roomId = roomId;
            room.player1Uid = packet.getUid();
            room.player2Uid = 0; // 等待第二个玩家
            room.currentFrame = 0;
            room.isPlaying = false;
            room.player1Bev = bev;
            room.player2Bev = nullptr;
            
            // 初始化玩家状态
            room.player1State.uid = packet.getUid();
            room.player1State.x = 0;
            room.player1State.y = 0;
            room.player1State.z = 0;
            room.player1State.rotX = 0;
            room.player1State.rotY = 0;
            room.player1State.shootState = 0;
            room.player1State.health = 100;
            room.player1State.kills = 0;
            room.player1State.deaths = 0;
            
            rooms_[roomId] = room;
            {
                std::lock_guard<std::mutex> lock(uidToBevMutex_);
                uidToBev_[packet.getUid()] = bev;
            }
            
            LOG_INFO("Game room created: " + roomId);
            
            json resp;
            resp["code"] = 0;
            resp["message"] = "Waiting for opponent";
            sendResponse(bev, static_cast<uint32_t>(common::protocol::MessageId::GAME_START),
                        packet.getUid(), resp.dump());
            break;
        }
        
        default:
            LOG_WARN("Unknown message ID: " + std::to_string(packet.getMessageId()));
            break;
    }
}

void LogicServer::handleUdpFrame(const sockaddr_in& clientAddr, const std::vector<uint8_t>& data) {
    if (data.size() < common::net::UdpFrame::FRAME_SIZE) {
        return;
    }
    
    // 解析帧数据
    common::net::UdpFrame frame;
    size_t offset = 0;
    
    // 帧序号
    frame.frameSeq = 0;
    for (int i = 0; i < 4; ++i) {
        frame.frameSeq |= (static_cast<uint32_t>(data[offset++]) << (i * 8));
    }
    
    // 坐标
    std::memcpy(&frame.positionX, &data[offset], 4); offset += 4;
    std::memcpy(&frame.positionY, &data[offset], 4); offset += 4;
    std::memcpy(&frame.positionZ, &data[offset], 4); offset += 4;
    
    // 旋转角
    std::memcpy(&frame.rotationX, &data[offset], 4); offset += 4;
    std::memcpy(&frame.rotationY, &data[offset], 4); offset += 4;
    
    // 射击状态
    frame.shootState = data[offset++];
    
    LOG_DEBUG("Received UDP frame: " + std::to_string(frame.frameSeq));
}

void LogicServer::gameLoop() {
    LOG_INFO("Game loop started");
    
    const auto frameInterval = std::chrono::milliseconds(1000 / 30); // 30 FPS
    
    while (running_) {
        auto loopStart = std::chrono::steady_clock::now();
        
        try {
            std::lock_guard<std::mutex> lock(roomsMutex_);
            
            // 遍历所有房间，广播帧数据
            for (auto& pair : rooms_) {
                GameRoom& room = pair.second;
                
                if (room.isPlaying) {
                    room.currentFrame++;
                    broadcastFrame(&room);
                }
            }
        } catch (const std::exception& e) {
            LOG_ERROR("Game loop error: " + std::string(e.what()));
        }
        
        // 控制帧率
        auto loopEnd = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(loopEnd - loopStart);
        
        if (elapsed < frameInterval) {
            std::this_thread::sleep_for(frameInterval - elapsed);
        }
    }
    
    LOG_INFO("Game loop stopped");
}

void LogicServer::broadcastFrame(GameRoom* room) {
    if (!room || !room->isPlaying) {
        return;
    }
    
    // 构建帧数据包
    common::net::UdpFrame frame;
    frame.frameSeq = room->currentFrame;
    frame.positionX = room->player1State.x;
    frame.positionY = room->player1State.y;
    frame.positionZ = room->player1State.z;
    frame.rotationX = room->player1State.rotX;
    frame.rotationY = room->player1State.rotY;
    frame.shootState = room->player1State.shootState;
    
    // 序列化帧数据
    std::vector<uint8_t> data(common::net::UdpFrame::FRAME_SIZE);
    size_t offset = 0;
    
    // 帧序号
    for (int i = 0; i < 4; ++i) {
        data[offset++] = static_cast<uint8_t>((frame.frameSeq >> (i * 8)) & 0xFF);
    }
    
    // 坐标
    std::memcpy(&data[offset], &frame.positionX, 4); offset += 4;
    std::memcpy(&data[offset], &frame.positionY, 4); offset += 4;
    std::memcpy(&data[offset], &frame.positionZ, 4); offset += 4;
    
    // 旋转角
    std::memcpy(&data[offset], &frame.rotationX, 4); offset += 4;
    std::memcpy(&data[offset], &frame.rotationY, 4); offset += 4;
    
    // 射击状态
    data[offset++] = frame.shootState;
    
    // TODO: 通过UDP发送给客户端
}

void LogicServer::endGame(GameRoom* room, uint64_t winnerUid) {
    if (!room) {
        return;
    }
    
    room->isPlaying = false;
    
    // 保存战斗记录到数据库
    try {
        auto conn = common::db::MySqlConnectionPool::getInstance().getConnection();
        if (conn) {
            common::db::PreparedStatementPtr pstmt(conn->getConnection()->prepareStatement(
                "UPDATE battle_records SET winner_uid = ?, end_time = NOW(), "
                "duration_seconds = TIMESTAMPDIFF(SECOND, start_time, NOW()) "
                "WHERE room_id = ?"));
            pstmt->setUInt64(1, winnerUid);
            pstmt->setString(2, room->roomId);
            pstmt->executeUpdate();
            
            common::db::MySqlConnectionPool::getInstance().releaseConnection(conn);
        }
    } catch (const std::exception& e) {
        LOG_ERROR("End game error: " + std::string(e.what()));
    }
    
    // 通知玩家游戏结束
    json resp;
    resp["code"] = 0;
    resp["message"] = "Game ended";
    resp["winner_uid"] = winnerUid;
    
    if (room->player1Bev) {
        sendResponse(room->player1Bev, 
                    static_cast<uint32_t>(common::protocol::MessageId::GAME_END),
                    room->player1Uid, resp.dump());
    }
    
    if (room->player2Bev) {
        sendResponse(room->player2Bev,
                    static_cast<uint32_t>(common::protocol::MessageId::GAME_END),
                    room->player2Uid, resp.dump());
    }
    
    LOG_INFO("Game ended in room " + room->roomId + ", winner: " + std::to_string(winnerUid));
}

void LogicServer::sendResponse(struct bufferevent* bev, uint32_t messageId, uint64_t uid,
                              const std::string& body) {
    if (!bev) {
        return;
    }
    
    common::net::Packet packet(messageId, uid, body);
    auto data = packet.serialize();
    
    evbuffer* output = bufferevent_get_output(bev);
    evbuffer_add(output, data.data(), data.size());
}

} // namespace logic
