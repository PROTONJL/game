#pragma once

#include <event2/event.h>
#include <event2/listener.h>
#include <event2/bufferevent.h>
#include "../common/net/packet.h"
#include "../common/db/mysql_pool.h"
#include "../common/db/redis_client.h"

namespace data {

class DataServer {
public:
    DataServer();
    ~DataServer();
    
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
    
    // 查询玩家资料
    void handleQueryProfile(struct bufferevent* bev, uint64_t uid, const std::string& body);
    
    // 更新战斗统计
    void handleUpdateStats(struct bufferevent* bev, uint64_t uid, const std::string& body);
    
    // 心跳处理
    void handleHeartbeat(struct bufferevent* bev, uint64_t uid, const std::string& body);
    
    // 发送响应
    void sendResponse(struct bufferevent* bev, uint32_t messageId, uint64_t uid,
                     const std::string& body);
    
    // 心跳定时器回调
    static void onHeartbeatTimer(evutil_socket_t fd, short events, void* ptr);
    void checkHeartbeats();
    
    struct event_base* base_ = nullptr;
    struct evconnlistener* listener_ = nullptr;
    struct event* heartbeatTimer_ = nullptr;  // 心跳定时器
};

} // namespace data
