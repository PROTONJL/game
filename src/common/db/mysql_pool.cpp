#include "mysql_pool.h"
#include <mysql_connection.h>
#include <cppconn/driver.h>
#include <cppconn/exception.h>
#include "../log/logger.h"

namespace common {
namespace db {

MySqlConnection::MySqlConnection(const std::string& host, uint16_t port,
                                 const std::string& user, const std::string& password,
                                 const std::string& database)
    : driver_(nullptr), connection_(nullptr) {
    try {
        driver_ = get_driver_instance();
        
        std::string url = "tcp://" + host + ":" + std::to_string(port);
        connection_ = driver_->connect(url, user, password);
        
        // 选择数据库
        connection_->setSchema(database);
        
        // 设置连接属性
        connection_->setClientOption("characterSetResults", "utf8");
        
        LOG_INFO("MySQL connection established to " + host + ":" + std::to_string(port));
    } catch (sql::SQLException& e) {
        LOG_ERROR("MySQL connection failed: " + std::string(e.what()));
        throw;
    }
}

MySqlConnection::~MySqlConnection() {
    if (connection_) {
        delete connection_;
        connection_ = nullptr;
    }
}

bool MySqlConnection::isValid() const {
    if (!connection_) {
        return false;
    }
    
    try {
        // isValid() 是轻量级检查，只检查连接是否被关闭
        return connection_->isValid();
    } catch (const std::exception& e) {
        LOG_WARN("MySQL connection isValid check failed: " + std::string(e.what()));
        return false;
    }
}

// MySqlConnectionPool implementation
MySqlConnectionPool& MySqlConnectionPool::getInstance() {
    static MySqlConnectionPool instance;
    return instance;
}

void MySqlConnectionPool::init(const std::string& host, uint16_t port,
                               const std::string& user, const std::string& password,
                               const std::string& database,
                               size_t initialSize, size_t maxSize, size_t idleTimeout) {
    host_ = host;
    port_ = port;
    user_ = user;
    password_ = password;
    database_ = database;
    initialSize_ = initialSize;
    maxSize_ = maxSize;
    idleTimeout_ = idleTimeout;
    
    activeConnections_ = 0;
    totalCreated_ = 0;
    totalDestroyed_ = 0;
    totalAcquired_ = 0;
    totalReleased_ = 0;
    isShutdown_ = false;
    
    // 懒加载：只创建初始连接数
    for (size_t i = 0; i < initialSize_; ++i) {
        try {
            auto conn = std::make_shared<MySqlConnection>(host_, port_, user_, password_, database_);
            pool_.push(conn);
            activeConnections_++;
            totalCreated_++;
        } catch (const std::exception& e) {
            LOG_ERROR("Failed to create initial MySQL connection: " + std::string(e.what()));
        }
    }
    
    LOG_INFO("MySQL connection pool initialized: initial=" + std::to_string(initialSize_) +
             ", max=" + std::to_string(maxSize_) +
             ", idle_timeout=" + std::to_string(idleTimeout_) + "s");
}

std::shared_ptr<MySqlConnection> MySqlConnectionPool::getConnection(int timeoutMs) {
    std::unique_lock<std::mutex> lock(mutex_);
    
    if (isShutdown_) {
        LOG_ERROR("Connection pool is shutdown");
        return nullptr;
    }
    
    // 等待可用连接 (带超时)
    bool hasConnection = cv_.wait_for(lock, std::chrono::milliseconds(timeoutMs), [this]() {
        return !pool_.empty() || isShutdown_;
    });
    
    if (isShutdown_) {
        return nullptr;
    }
    
    // 超时处理
    if (!hasConnection || pool_.empty()) {
        // 如果还没达到最大连接数，创建新连接
        if (activeConnections_ < maxSize_) {
            LOG_WARN("Connection pool exhausted, creating new connection (active=" + 
                    std::to_string(activeConnections_) + "/" + std::to_string(maxSize_) + ")");
            
            try {
                auto conn = std::make_shared<MySqlConnection>(host_, port_, user_, password_, database_);
                activeConnections_++;
                totalCreated_++;
                totalAcquired_++;
                return conn;
            } catch (const std::exception& e) {
                LOG_ERROR("Failed to create new MySQL connection: " + std::string(e.what()));
                return nullptr;
            }
        }
        
        LOG_ERROR("Connection pool timeout after " + std::to_string(timeoutMs) + "ms");
        return nullptr;
    }
    
    auto conn = pool_.front();
    pool_.pop();
    totalAcquired_++;
    
    // 检查连接是否仍然有效
    if (!conn->isValid()) {
        LOG_WARN("Got invalid connection, creating new one");
        activeConnections_--;  // 旧连接失效
        totalDestroyed_++;
        
        try {
            conn = std::make_shared<MySqlConnection>(host_, port_, user_, password_, database_);
            activeConnections_++;
            totalCreated_++;
        } catch (const std::exception& e) {
            LOG_ERROR("Failed to create new MySQL connection: " + std::string(e.what()));
            return nullptr;
        }
    }
    
    return conn;
}

void MySqlConnectionPool::releaseConnection(std::shared_ptr<MySqlConnection> conn) {
    if (!conn) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(mutex_);
    totalReleased_++;
    
    if (isShutdown_) {
        // 如果已关闭，直接销毁连接
        activeConnections_--;
        totalDestroyed_++;
        return;
    }
    
    if (conn->isValid()) {
        pool_.push(conn);
        cv_.notify_one();
    } else {
        // 无效连接，销毁
        activeConnections_--;
        totalDestroyed_++;
        LOG_WARN("Released invalid connection, destroyed");
    }
}

void MySqlConnectionPool::shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (isShutdown_) {
        return;
    }
    
    isShutdown_ = true;
    
    // 清空连接池
    while (!pool_.empty()) {
        pool_.pop();
        totalDestroyed_++;
    }
    
    activeConnections_ = 0;
    
    LOG_INFO("MySQL connection pool shutdown: total_created=" + std::to_string(totalCreated_) +
             ", total_destroyed=" + std::to_string(totalDestroyed_) +
             ", total_acquired=" + std::to_string(totalAcquired_));
    
    cv_.notify_all();  // 唤醒所有等待的线程
}

MySqlConnectionPool::PoolStats MySqlConnectionPool::getStats() const {
    return PoolStats {
        activeConnections_,
        pool_.size(),
        totalCreated_,
        totalDestroyed_,
        totalAcquired_,
        totalReleased_
    };
}

void MySqlConnectionPool::healthCheck() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (isShutdown_) {
        return;
    }
    
    // 检查空闲连接的有效性
    std::queue<std::shared_ptr<MySqlConnection>> validConnections;
    size_t invalidCount = 0;
    
    while (!pool_.empty()) {
        auto conn = pool_.front();
        pool_.pop();
        
        if (conn->isValid()) {
            validConnections.push(conn);
        } else {
            invalidCount++;
            totalDestroyed_++;
            LOG_WARN("Health check: removed invalid idle connection");
        }
    }
    
    pool_ = std::move(validConnections);
    activeConnections_ -= invalidCount;
    
    // 补充连接到初始大小
    size_t neededConnections = initialSize_ - pool_.size();
    if (neededConnections > 0 && activeConnections_ < maxSize_) {
        for (size_t i = 0; i < neededConnections && activeConnections_ < maxSize_; ++i) {
            try {
                auto conn = std::make_shared<MySqlConnection>(host_, port_, user_, password_, database_);
                pool_.push(conn);
                activeConnections_++;
                totalCreated_++;
            } catch (const std::exception& e) {
                LOG_ERROR("Health check: failed to create replacement connection: " + std::string(e.what()));
                break;
            }
        }
    }
    
    if (invalidCount > 0) {
        LOG_INFO("Health check completed: removed=" + std::to_string(invalidCount) +
                 ", active=" + std::to_string(activeConnections_) +
                 ", idle=" + std::to_string(pool_.size()));
    }
}

MySqlConnectionPool::~MySqlConnectionPool() {
    shutdown();
}

} // namespace db
} // namespace common
