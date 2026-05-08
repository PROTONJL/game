#pragma once

#include <string>
#include <memory>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <type_traits>
#include <mysql_connection.h>
#include <cppconn/prepared_statement.h>
#include <cppconn/resultset.h>

namespace common {
namespace db {

class MySqlConnection {
public:
    MySqlConnection(const std::string& host, uint16_t port, 
                   const std::string& user, const std::string& password,
                   const std::string& database);
    ~MySqlConnection();
    
    // 获取原生连接
    sql::Connection* getConnection() { return connection_; }
    
    // 检查连接是否有效
    bool isValid() const;
    
    // 执行参数化查询 (防止SQL注入)
    template<typename... Args>
    std::unique_ptr<sql::ResultSet> executeQuery(const std::string& sql, Args&&... args) {
        auto pstmt = std::unique_ptr<sql::PreparedStatement>(connection_->prepareStatement(sql));
        bindParams(pstmt.get(), 1, std::forward<Args>(args)...);
        return std::unique_ptr<sql::ResultSet>(pstmt->executeQuery());
    }
    
    // 执行参数化更新
    template<typename... Args>
    int executeUpdate(const std::string& sql, Args&&... args) {
        auto pstmt = std::unique_ptr<sql::PreparedStatement>(connection_->prepareStatement(sql));
        bindParams(pstmt.get(), 1, std::forward<Args>(args)...);
        return pstmt->executeUpdate();
    }

private:
    void bindParams(sql::PreparedStatement* /*pstmt*/, int /*index*/) {}
    
    template<typename T, typename... Args>
    void bindParams(sql::PreparedStatement* pstmt, int index, T&& value, Args&&... args) {
        if constexpr (std::is_same_v<std::decay_t<T>, std::string>) {
            pstmt->setString(index, value);
        } else if constexpr (std::is_integral_v<std::decay_t<T>>) {
            pstmt->setInt64(index, static_cast<int64_t>(value));
        } else if constexpr (std::is_floating_point_v<std::decay_t<T>>) {
            pstmt->setDouble(index, value);
        }
        bindParams(pstmt, index + 1, std::forward<Args>(args)...);
    }
    
private:
    sql::Driver* driver_;
    sql::Connection* connection_;
};

class MySqlConnectionPool {
public:
    static MySqlConnectionPool& getInstance();
    
    // 初始化连接池
    void init(const std::string& host, uint16_t port,
             const std::string& user, const std::string& password,
             const std::string& database, 
             size_t initialSize = 5,      // 初始连接数
             size_t maxSize = 20,         // 最大连接数
             size_t idleTimeout = 300);   // 空闲超时(秒)
    
    // 获取连接 (带超时)
    std::shared_ptr<MySqlConnection> getConnection(int timeoutMs = 5000);
    
    // 释放连接
    void releaseConnection(std::shared_ptr<MySqlConnection> conn);
    
    // 关闭连接池
    void shutdown();
    
    // 获取连接池状态 (用于监控)
    struct PoolStats {
        size_t activeConnections;   // 活跃连接数
        size_t idleConnections;     // 空闲连接数
        size_t totalCreated;        // 累计创建连接数
        size_t totalDestroyed;      // 累计销毁连接数
        size_t totalAcquired;       // 累计获取连接数
        size_t totalReleased;       // 累计释放连接数
    };
    PoolStats getStats() const;
    
    // 定时健康检查 (由外部定时器调用)
    void healthCheck();
    
private:
    MySqlConnectionPool() = default;
    ~MySqlConnectionPool();
    MySqlConnectionPool(const MySqlConnectionPool&) = delete;
    MySqlConnectionPool& operator=(const MySqlConnectionPool&) = delete;
    
    std::queue<std::shared_ptr<MySqlConnection>> pool_;
    std::mutex mutex_;
    std::condition_variable cv_;
    
    std::string host_;
    uint16_t port_;
    std::string user_;
    std::string password_;
    std::string database_;
    
    size_t initialSize_;     // 初始连接数
    size_t maxSize_;         // 最大连接数
    size_t idleTimeout_;     // 空闲超时时间
    
    // 连接池状态
    size_t activeConnections_;   // 当前活跃连接数
    size_t totalCreated_;        // 累计创建连接数
    size_t totalDestroyed_;      // 累计销毁连接数
    size_t totalAcquired_;       // 累计获取连接数
    size_t totalReleased_;       // 累计释放连接数
    
    bool isShutdown_;            // 是否已关闭
};

} // namespace db
} // namespace common
