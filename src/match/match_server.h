#pragma once

#include <event2/event.h>
#include <event2/listener.h>
#include <event2/bufferevent.h>
#include <queue>
#include <unordered_map>
#include <mutex>
#include <thread>
#include <chrono>
#include "../common/net/packet.h"
#include "../common/db/mysql_pool.h"
#include "../common/db/redis_client.h"
#include "../common/db/resource_manager.h"

namespace match {

struct MatchPlayer {
    uint64_t uid;
    int rankScore;
    std::chrono::steady_clock::time_point joinTime;
    struct bufferevent* bev;
};

class MatchServer {
public:
    MatchServer();
    ~MatchServer();
    
    // 启动服务
    bool start(uint16_t port);
    
    // 停止服务
    void stop();
    
private:
    // TCP回调函数
    static void onAccept(evconnlistener* listener, evutil_socket_t fd,
                        struct sockaddr* addr, int socklen, void* ptr);
    
    static void onRead(struct bufferevent* bev, void* ptr);
    static void onEvent(struct bufferevent* bev, short events, void* ptr);
    
    // 处理消息
    void handleMessage(struct bufferevent* bev, const common::net::Packet& packet);
    
    // 匹配请求
    void handleMatchRequest(struct bufferevent* bev, uint64_t uid, const std::string& body);
    
    // 取消匹配
    void handleMatchCancel(struct bufferevent* bev, uint64_t uid, const std::string& body);
    
    // 心跳处理
    void handleHeartbeat(struct bufferevent* bev, uint64_t uid, const std::string& body);
    
    // 匹配线程
    void matchThreadFunc();
    
    // 执行匹配
    bool tryMatchPlayers();
    
    // 创建房间
    void createRoom(const MatchPlayer& player1, const MatchPlayer& player2);
    
    // 发送响应
    void sendResponse(struct bufferevent* bev, uint32_t messageId, uint64_t uid,
                     const std::string& body);
    
    // 心跳定时器回调
    static void onHeartbeatTimer(evutil_socket_t fd, short events, void* ptr);
    void checkHeartbeats();
    
    struct event_base* base_ = nullptr;
    struct evconnlistener* listener_ = nullptr;
    struct event* heartbeatTimer_ = nullptr;  // 心跳定时器
    
    // 匹配队列
    std::queue<MatchPlayer> matchQueue_;
    std::mutex queueMutex_;
    
    // 匹配线程
    std::thread matchThread_;
    bool running_ = false;
    
    // 等待超时的玩家
    std::unordered_map<uint64_t, MatchPlayer> waitingPlayers_;
};

} // namespace match
