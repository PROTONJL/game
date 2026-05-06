#include "gate_server.h"
#include "../common/log/logger.h"
#include <event2/buffer.h>
#include <arpa/inet.h>
#include <cstring>

namespace gate {

GateServer::GateServer() : base_(nullptr), tcpListener_(nullptr), 
                           udpSocket_(-1), udpEvent_(nullptr), heartbeatTimer_(nullptr) {
}

GateServer::~GateServer() {
    stop();
}

bool GateServer::start(uint16_t tcpPort, uint16_t udpPort) {
    LOG_INFO("Starting GateServer...");
    
    // 创建event_base
    base_ = event_base_new();
    if (!base_) {
        LOG_ERROR("Failed to create event_base");
        return false;
    }
    
    // 初始化连接管理器
    common::net::ConnectionManager::getInstance().init(1000, 30);  // 最大1000连接，30秒心跳超时
    
    // 设置连接管理器的回调
    auto& connMgr = common::net::ConnectionManager::getInstance();
    connMgr.setHeartbeatTimeoutCallback([&connMgr](evutil_socket_t fd, uint64_t uid) {
        LOG_WARN("Heartbeat timeout, closing connection: fd=" + std::to_string(fd));
        // 关闭bufferevent
        auto conn = connMgr.getConnection(fd);
        if (conn && conn->bev) {
            bufferevent_free(conn->bev);
        }
    });
    
    connMgr.setConnectionCloseCallback([this](evutil_socket_t fd, uint64_t uid) {
        // 清理本地映射
        std::lock_guard<std::mutex> lock(clientsMutex_);
        uidToSocket_.erase(uid);
        tcpClients_.erase(fd);
    });
    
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
    
    // 启动心跳定时器（每10秒检查一次）
    struct timeval heartbeatInterval;
    heartbeatInterval.tv_sec = 10;
    heartbeatInterval.tv_usec = 0;
    
    heartbeatTimer_ = event_new(base_, -1, EV_PERSIST, onHeartbeatTimer, this);
    event_add(heartbeatTimer_, &heartbeatInterval);
    
    LOG_INFO("Heartbeat timer started: interval=10s, timeout=30s");
    
    // 运行事件循环
    LOG_INFO("GateServer is running...");
    event_base_dispatch(base_);
    
    return true;
}

void GateServer::stop() {
    LOG_INFO("Stopping GateServer...");
    
    // 停止心跳定时器
    if (heartbeatTimer_) {
        event_free(heartbeatTimer_);
        heartbeatTimer_ = nullptr;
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
    
    // 清理客户端连接
    std::lock_guard<std::mutex> lock(clientsMutex_);
    for (auto& pair : tcpClients_) {
        if (pair.second.bev) {
            bufferevent_free(pair.second.bev);
        }
    }
    tcpClients_.clear();
    uidToSocket_.clear();
}

void GateServer::onTcpAccept(evconnlistener* listener, evutil_socket_t fd,
                             struct sockaddr* addr, int socklen, void* ptr) {
    auto* server = static_cast<GateServer*>(ptr);
    
    // 检查连接数限制
    if (common::net::ConnectionManager::getInstance().isConnectionLimitReached()) {
        LOG_WARN("Connection limit reached, rejecting new connection");
        close(fd);
        return;
    }
    
    LOG_INFO("New TCP connection from " + 
             std::string(inet_ntoa(((sockaddr_in*)addr)->sin_addr)));
    
    // 创建bufferevent
    struct bufferevent* bev = bufferevent_socket_new(server->base_, fd, BEV_OPT_CLOSE_ON_FREE);
    if (!bev) {
        LOG_ERROR("Failed to create bufferevent");
        close(fd);
        return;
    }
    
    // 设置回调
    bufferevent_setcb(bev, onTcpRead, nullptr, onTcpEvent, server);
    bufferevent_enable(bev, EV_READ | EV_WRITE);
    
    // 添加到连接管理器
    common::net::ConnectionManager::getInstance().addConnection(fd, bev);
    
    // 保存客户端信息（兼容旧代码）
    std::lock_guard<std::mutex> lock(server->clientsMutex_);
    ClientInfo info;
    info.bev = bev;
    memcpy(&info.addr, addr, socklen);
    info.uid = 0;
    server->tcpClients_[fd] = info;
}

void GateServer::onTcpRead(struct bufferevent* bev, void* ptr) {
    auto* server = static_cast<GateServer*>(ptr);
    evutil_socket_t fd = bufferevent_getfd(bev);
    
    // 更新活跃时间
    common::net::ConnectionManager::getInstance().updateActiveTime(fd);
    
    struct evbuffer* input = bufferevent_get_input(bev);
    size_t len = evbuffer_get_length(input);
    
    if (len == 0) {
        return;
    }
    
    // 读取数据
    std::vector<uint8_t> data(len);
    evbuffer_remove(input, data.data(), len);
    
    // 处理消息
    server->handleTcpMessage(bev, data);
}

void GateServer::onTcpEvent(struct bufferevent* bev, short events, void* ptr) {
    auto* server = static_cast<GateServer*>(ptr);
    evutil_socket_t fd = bufferevent_getfd(bev);
    
    if (events & BEV_EVENT_EOF) {
        LOG_INFO("TCP connection closed: fd=" + std::to_string(fd));
    } else if (events & BEV_EVENT_ERROR) {
        LOG_ERROR("TCP connection error: fd=" + std::to_string(fd));
    } else if (events & BEV_EVENT_TIMEOUT) {
        LOG_WARN("TCP connection timeout: fd=" + std::to_string(fd));
    }
    
    // 从连接管理器移除
    common::net::ConnectionManager::getInstance().removeConnection(fd);
    
    bufferevent_free(bev);
}

void GateServer::onUdpRead(evutil_socket_t fd, short events, void* ptr) {
    auto* server = static_cast<GateServer*>(ptr);
    
    sockaddr_in clientAddr;
    socklen_t addrLen = sizeof(clientAddr);
    
    std::vector<uint8_t> data(1024);
    ssize_t len = recvfrom(fd, data.data(), data.size(), 0,
                          (struct sockaddr*)&clientAddr, &addrLen);
    
    if (len > 0) {
        data.resize(len);
        server->handleUdpMessage(clientAddr, data);
    }
}

void GateServer::handleTcpMessage(struct bufferevent* bev, const std::vector<uint8_t>& data) {
    // 解析消息包
    common::net::Packet packet;
    if (!packet.deserialize(data.data(), data.size())) {
        LOG_WARN("Failed to deserialize TCP packet");
        return;
    }
    
    // 更新UID映射
    evutil_socket_t fd = bufferevent_getfd(bev);
    std::lock_guard<std::mutex> lock(clientsMutex_);
    
    auto it = tcpClients_.find(fd);
    if (it != tcpClients_.end()) {
        if (it->second.uid != 0 && it->second.uid != packet.getUid()) {
            uidToSocket_.erase(it->second.uid);
        }
        it->second.uid = packet.getUid();
        uidToSocket_[packet.getUid()] = fd;
    }
    
    // 转发到后端服务
    forwardToBackend(packet.getUid(), data);
}

void GateServer::handleUdpMessage(const sockaddr_in& clientAddr, 
                                  const std::vector<uint8_t>& data) {
    // UDP帧同步消息，直接转发到逻辑服
    // TODO: 实现UDP消息转发逻辑
    LOG_DEBUG("Received UDP message, size: " + std::to_string(data.size()));
}

void GateServer::forwardToBackend(uint64_t uid, const std::vector<uint8_t>& data) {
    // TODO: 根据消息类型转发到不同的后端服务
    // 目前只是简单的日志记录
    LOG_DEBUG("Forwarding message to backend, uid: " + std::to_string(uid));
}

void GateServer::onHeartbeatTimer(evutil_socket_t fd, short events, void* ptr) {
    auto* server = static_cast<GateServer*>(ptr);
    server->checkHeartbeats();
}

void GateServer::checkHeartbeats() {
    common::net::ConnectionManager::getInstance().checkHeartbeat();
    
    // 打印连接统计
    auto stats = common::net::ConnectionManager::getInstance().getStats();
    LOG_DEBUG("Connection stats: total=" + std::to_string(stats.totalConnections) +
              "/" + std::to_string(stats.maxConnections) +
              ", auth=" + std::to_string(stats.authenticatedCount) +
              ", accepted=" + std::to_string(stats.totalAccepted) +
              ", rejected=" + std::to_string(stats.totalRejected) +
              ", timeout=" + std::to_string(stats.totalTimeout));
}

} // namespace gate
