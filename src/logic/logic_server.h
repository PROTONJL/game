#pragma once

#include <event2/event.h>
#include <event2/listener.h>
#include <event2/bufferevent.h>
#include <unordered_map>
#include <mutex>
#include <thread>
#include <chrono>
#include "../common/net/packet.h"
#include "../common/db/mysql_pool.h"

namespace logic {

struct PlayerState {
    uint64_t uid;
    float x, y, z;
    float rotX, rotY;
    uint8_t shootState;
    int health;
    int kills;
    int deaths;
};

struct GameRoom {
    std::string roomId;
    uint64_t player1Uid;
    uint64_t player2Uid;
    PlayerState player1State;
    PlayerState player2State;
    uint32_t currentFrame;
    bool isPlaying;
    std::chrono::steady_clock::time_point startTime;
    struct bufferevent* player1Bev;
    struct bufferevent* player2Bev;
};

class LogicServer {
public:
    LogicServer();
    ~LogicServer();
    
    // 启动服务
    bool start(uint16_t tcpPort, uint16_t udpPort);
    
    // 停止服务
    void stop();
    
private:
    // TCP回调函数
    static void onTcpAccept(evconnlistener* listener, evutil_socket_t fd,
                           struct sockaddr* addr, int socklen, void* ptr);
    
    static void onTcpRead(struct bufferevent* bev, void* ptr);
    static void onTcpEvent(struct bufferevent* bev, short events, void* ptr);
    
    // UDP回调函数
    static void onUdpRead(evutil_socket_t fd, short events, void* ptr);
    
    // 处理消息
    void handleTcpMessage(struct bufferevent* bev, const common::net::Packet& packet);
    void handleUdpFrame(const sockaddr_in& clientAddr, const std::vector<uint8_t>& data);
    
    // 游戏循环
    void gameLoop();
    
    // 广播帧数据
    void broadcastFrame(GameRoom* room);
    
    // 结束游戏
    void endGame(GameRoom* room, uint64_t winnerUid);
    
    // 发送响应
    void sendResponse(struct bufferevent* bev, uint32_t messageId, uint64_t uid,
                     const std::string& body);
    
    struct event_base* base_ = nullptr;
    struct evconnlistener* tcpListener_ = nullptr;
    evutil_socket_t udpSocket_ = -1;
    struct event* udpEvent_ = nullptr;
    
    // 房间管理
    std::unordered_map<std::string, GameRoom> rooms_;
    std::mutex roomsMutex_;
    
    // 游戏循环线程
    std::thread gameThread_;
    bool running_ = false;
    
    // UID到bufferevent的映射
    std::unordered_map<uint64_t, struct bufferevent*> uidToBev_;
    std::mutex uidToBevMutex_;
};

} // namespace logic
