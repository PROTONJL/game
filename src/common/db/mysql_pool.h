#pragma once

#include <string>
#include <memory>
#include <queue>
#include <mutex>
#include <condition_variable>

// 前向声明
namespace sql {
    class Connection;
    class Driver;
}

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
             const std::string& database, size_t poolSize = 10);
    
    // 获取连接
    std::shared_ptr<MySqlConnection> getConnection();
    
    // 释放连接
    void releaseConnection(std::shared_ptr<MySqlConnection> conn);
    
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
    size_t poolSize_;
};

} // namespace db
} // namespace common
