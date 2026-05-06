#include "connection_manager.h"
#include "../log/logger.h"
#include <algorithm>

namespace common {
namespace net {

ConnectionManager& ConnectionManager::getInstance() {
    static ConnectionManager instance;
    return instance;
}

void ConnectionManager::init(size_t maxConnections, int heartbeatTimeoutSec) {
    std::lock_guard<std::mutex> lock(mutex_);
    maxConnections_ = maxConnections;
    heartbeatTimeoutSec_ = heartbeatTimeoutSec;
    totalAccepted_ = 0;
    totalRejected_ = 0;
    totalTimeout_ = 0;
    
    LOG_INFO("ConnectionManager initialized: max_connections=" + std::to_string(maxConnections_) +
             ", heartbeat_timeout=" + std::to_string(heartbeatTimeoutSec_) + "s");
}

void ConnectionManager::addConnection(evutil_socket_t fd, struct bufferevent* bev) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (connections_.size() >= maxConnections_) {
        totalRejected_++;
        LOG_WARN("Connection limit reached (" + std::to_string(maxConnections_) + "), rejecting new connection");
        return;
    }
    
    ClientConnection conn;
    conn.bev = bev;
    conn.fd = fd;
    conn.uid = 0;
    conn.state = ConnectionState::CONNECTED;
    conn.lastActiveTime = std::chrono::steady_clock::now();
    conn.connectTime = std::chrono::steady_clock::now();
    conn.heartbeatMissCount = 0;
    conn.bytesReceived = 0;
    conn.bytesSent = 0;
    conn.messageCount = 0;
    
    connections_[fd] = conn;
    totalAccepted_++;
    
    LOG_INFO("New connection added: fd=" + std::to_string(fd) + 
             ", total=" + std::to_string(connections_.size()));
}

void ConnectionManager::removeConnection(evutil_socket_t fd) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = connections_.find(fd);
    if (it != connections_.end()) {
        uint64_t uid = it->second.uid;
        
        // 从uid映射中移除
        if (uid > 0) {
            uidToSocket_.erase(uid);
        }
        
        // 记录断开前的统计
        size_t bytesRecv = it->second.bytesReceived;
        size_t bytesSent = it->second.bytesSent;
        size_t msgCount = it->second.messageCount;
        auto duration = std::chrono::steady_clock::now() - it->second.connectTime;
        auto seconds = std::chrono::duration_cast<std::chrono::seconds>(duration).count();
        
        connections_.erase(it);
        
        LOG_INFO("Connection removed: fd=" + std::to_string(fd) + 
                 ", uid=" + std::to_string(uid) +
                 ", duration=" + std::to_string(seconds) + "s" +
                 ", recv=" + std::to_string(bytesRecv) + "B" +
                 ", sent=" + std::to_string(bytesSent) + "B" +
                 ", msgs=" + std::to_string(msgCount));
        
        // 调用断开回调
        if (connectionCloseCallback_) {
            connectionCloseCallback_(fd, uid);
        }
    }
}

void ConnectionManager::updateActiveTime(evutil_socket_t fd) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = connections_.find(fd);
    if (it != connections_.end()) {
        it->second.lastActiveTime = std::chrono::steady_clock::now();
        it->second.heartbeatMissCount = 0;  // 收到消息，重置心跳计数
    }
}

void ConnectionManager::setConnectionUid(evutil_socket_t fd, uint64_t uid) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = connections_.find(fd);
    if (it != connections_.end()) {
        // 如果之前有uid，从映射中移除
        if (it->second.uid > 0) {
            uidToSocket_.erase(it->second.uid);
        }
        
        it->second.uid = uid;
        uidToSocket_[uid] = fd;
        it->second.state = ConnectionState::AUTHENTICATED;
        
        LOG_INFO("Connection authenticated: fd=" + std::to_string(fd) + ", uid=" + std::to_string(uid));
    }
}

void ConnectionManager::setConnectionState(evutil_socket_t fd, ConnectionState state) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = connections_.find(fd);
    if (it != connections_.end()) {
        it->second.state = state;
    }
}

ClientConnection* ConnectionManager::getConnection(evutil_socket_t fd) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = connections_.find(fd);
    if (it != connections_.end()) {
        return &it->second;
    }
    return nullptr;
}

bool ConnectionManager::hasConnection(evutil_socket_t fd) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return connections_.find(fd) != connections_.end();
}

ClientConnection* ConnectionManager::getConnectionByUid(uint64_t uid) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = uidToSocket_.find(uid);
    if (it != uidToSocket_.end()) {
        auto connIt = connections_.find(it->second);
        if (connIt != connections_.end()) {
            return &connIt->second;
        }
    }
    return nullptr;
}

size_t ConnectionManager::getConnectionCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return connections_.size();
}

bool ConnectionManager::isConnectionLimitReached() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return connections_.size() >= maxConnections_;
}

void ConnectionManager::checkHeartbeat() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto now = std::chrono::steady_clock::now();
    std::vector<evutil_socket_t> timeoutConnections;
    
    for (auto& [fd, conn] : connections_) {
        auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
            now - conn.lastActiveTime).count();
        
        if (elapsed > heartbeatTimeoutSec_) {
            conn.heartbeatMissCount++;
            
            LOG_WARN("Heartbeat timeout: fd=" + std::to_string(fd) +
                     ", uid=" + std::to_string(conn.uid) +
                     ", elapsed=" + std::to_string(elapsed) + "s" +
                     ", miss_count=" + std::to_string(conn.heartbeatMissCount));
            
            if (conn.heartbeatMissCount >= ClientConnection::MAX_HEARTBEAT_MISS) {
                timeoutConnections.push_back(fd);
            }
        }
    }
    
    // 释放锁后处理超时连接（避免在回调中死锁）
    if (!timeoutConnections.empty()) {
        for (evutil_socket_t fd : timeoutConnections) {
            totalTimeout_++;
            LOG_ERROR("Closing timeout connection: fd=" + std::to_string(fd));
            
            // 调用超时回调
            if (heartbeatTimeoutCallback_) {
                uint64_t uid = connections_[fd].uid;
                heartbeatTimeoutCallback_(fd, uid);
            }
        }
    }
}

void ConnectionManager::setHeartbeatTimeoutCallback(HeartbeatTimeoutCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    heartbeatTimeoutCallback_ = callback;
}

void ConnectionManager::setConnectionCloseCallback(ConnectionCloseCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    connectionCloseCallback_ = callback;
}

ConnectionManager::Stats ConnectionManager::getStats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    Stats stats;
    stats.totalConnections = connections_.size();
    stats.maxConnections = maxConnections_;
    stats.totalAccepted = totalAccepted_;
    stats.totalRejected = totalRejected_;
    stats.totalTimeout = totalTimeout_;
    stats.authenticatedCount = 0;
    
    for (const auto& [fd, conn] : connections_) {
        if (conn.state == ConnectionState::AUTHENTICATED) {
            stats.authenticatedCount++;
        }
    }
    
    return stats;
}

} // namespace net
} // namespace common
