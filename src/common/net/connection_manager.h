#pragma once

#include <event2/bufferevent.h>
#include <event2/event.h>
#include <unordered_map>
#include <mutex>
#include <functional>
#include <chrono>
#include <cstdint>
#include <string>

namespace common {
namespace net {

// 连接状态
enum class ConnectionState {
    CONNECTED,      // 已连接
    AUTHENTICATED,  // 已认证（登录后）
    CLOSING         // 关闭中
};

// 客户端连接信息
struct ClientConnection {
    struct bufferevent* bev;
    evutil_socket_t fd;
    uint64_t uid;
    ConnectionState state;
    std::chrono::steady_clock::time_point lastActiveTime;
    std::chrono::steady_clock::time_point connectTime;
    
    // 心跳相关
    int heartbeatMissCount;       // 连续丢失心跳次数
    static constexpr int MAX_HEARTBEAT_MISS = 3;  // 最大允许丢失次数
    
    // 流量控制
    size_t bytesReceived;         // 接收字节数
    size_t bytesSent;             // 发送字节数
    size_t messageCount;          // 消息数量
};

// 连接管理器
class ConnectionManager {
public:
    static ConnectionManager& getInstance();
    
    // 初始化
    void init(size_t maxConnections = 1000, int heartbeatTimeoutSec = 30);
    
    // 添加连接
    void addConnection(evutil_socket_t fd, struct bufferevent* bev);
    
    // 移除连接
    void removeConnection(evutil_socket_t fd);
    
    // 更新连接活跃时间
    void updateActiveTime(evutil_socket_t fd);
    
    // 更新连接UID（登录后）
    void setConnectionUid(evutil_socket_t fd, uint64_t uid);
    
    // 设置连接状态
    void setConnectionState(evutil_socket_t fd, ConnectionState state);
    
    // 获取连接信息
    ClientConnection* getConnection(evutil_socket_t fd);
    
    // 检查连接是否存在
    bool hasConnection(evutil_socket_t fd) const;
    
    // 通过UID查找连接
    ClientConnection* getConnectionByUid(uint64_t uid);
    
    // 获取连接数
    size_t getConnectionCount() const;
    
    // 检查是否达到最大连接数
    bool isConnectionLimitReached() const;
    
    // 心跳检查（定期调用）
    void checkHeartbeat();
    
    // 设置心跳超时回调
    using HeartbeatTimeoutCallback = std::function<void(evutil_socket_t fd, uint64_t uid)>;
    void setHeartbeatTimeoutCallback(HeartbeatTimeoutCallback callback);
    
    // 设置连接断开回调
    using ConnectionCloseCallback = std::function<void(evutil_socket_t fd, uint64_t uid)>;
    void setConnectionCloseCallback(ConnectionCloseCallback callback);
    
    // 获取统计信息
    struct Stats {
        size_t totalConnections;      // 当前连接数
        size_t maxConnections;        // 最大连接数
        size_t authenticatedCount;    // 已认证连接数
        size_t totalAccepted;         // 累计接受连接数
        size_t totalRejected;         // 累计拒绝连接数
        size_t totalTimeout;          // 累计超时断开数
    };
    Stats getStats() const;
    
private:
    ConnectionManager() = default;
    ~ConnectionManager() = default;
    ConnectionManager(const ConnectionManager&) = delete;
    ConnectionManager& operator=(const ConnectionManager&) = delete;
    
    std::unordered_map<evutil_socket_t, ClientConnection> connections_;
    std::unordered_map<uint64_t, evutil_socket_t> uidToSocket_;
    mutable std::mutex mutex_;  // mutable 允许在 const 函数中锁定
    
    size_t maxConnections_;
    int heartbeatTimeoutSec_;
    
    HeartbeatTimeoutCallback heartbeatTimeoutCallback_;
    ConnectionCloseCallback connectionCloseCallback_;
    
    // 统计
    size_t totalAccepted_;
    size_t totalRejected_;
    size_t totalTimeout_;
};

} // namespace net
} // namespace common
