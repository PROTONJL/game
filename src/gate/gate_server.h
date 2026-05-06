#pragma once

#include <event2/event.h>
#include <event2/listener.h>
#include <event2/bufferevent.h>
#include <unordered_map>
#include <mutex>
#include "../common/net/packet.h"
#include "../common/net/connection_manager.h"

namespace gate {

class GateServer {
public:
    GateServer();
    ~GateServer();
    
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
    void handleTcpMessage(struct bufferevent* bev, const std::vector<uint8_t>& data);
    void handleUdpMessage(const sockaddr_in& clientAddr, const std::vector<uint8_t>& data);
    
    // 转发消息到后端服务
    void forwardToBackend(uint64_t uid, const std::vector<uint8_t>& data);
    
    // 心跳定时器回调
    static void onHeartbeatTimer(evutil_socket_t fd, short events, void* ptr);
    void checkHeartbeats();
    
    struct event_base* base_ = nullptr;
    struct evconnlistener* tcpListener_ = nullptr;
    evutil_socket_t udpSocket_ = -1;
    struct event* udpEvent_ = nullptr;
    struct event* heartbeatTimer_ = nullptr;  // 心跳定时器
    
    // 客户端连接管理
    struct ClientInfo {
        struct bufferevent* bev;
        sockaddr_in addr;
        uint64_t uid;
    };
    
    std::unordered_map<evutil_socket_t, ClientInfo> tcpClients_;
    std::unordered_map<uint64_t, evutil_socket_t> uidToSocket_;
    std::mutex clientsMutex_;
};

} // namespace gate
