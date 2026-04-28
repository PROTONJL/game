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
    return connection_ != nullptr && connection_->isValid();
}

// MySqlConnectionPool implementation
MySqlConnectionPool& MySqlConnectionPool::getInstance() {
    static MySqlConnectionPool instance;
    return instance;
}

void MySqlConnectionPool::init(const std::string& host, uint16_t port,
                               const std::string& user, const std::string& password,
                               const std::string& database, size_t poolSize) {
    host_ = host;
    port_ = port;
    user_ = user;
    password_ = password;
    database_ = database;
    poolSize_ = poolSize;
    
    // 创建连接池
    for (size_t i = 0; i < poolSize; ++i) {
        try {
            auto conn = std::make_shared<MySqlConnection>(host, port, user, password, database);
            pool_.push(conn);
        } catch (const std::exception& e) {
            LOG_ERROR("Failed to create MySQL connection: " + std::string(e.what()));
        }
    }
    
    LOG_INFO("MySQL connection pool initialized with " + std::to_string(poolSize) + " connections");
}

std::shared_ptr<MySqlConnection> MySqlConnectionPool::getConnection() {
    std::unique_lock<std::mutex> lock(mutex_);
    
    // 等待可用连接
    cv_.wait(lock, [this]() {
        return !pool_.empty();
    });
    
    auto conn = pool_.front();
    pool_.pop();
    
    // 检查连接是否仍然有效
    if (!conn->isValid()) {
        LOG_WARN("Got invalid connection, creating new one");
        try {
            conn = std::make_shared<MySqlConnection>(host_, port_, user_, password_, database_);
        } catch (const std::exception& e) {
            LOG_ERROR("Failed to create new MySQL connection: " + std::string(e.what()));
            return nullptr;
        }
    }
    
    return conn;
}

void MySqlConnectionPool::releaseConnection(std::shared_ptr<MySqlConnection> conn) {
    if (conn && conn->isValid()) {
        std::lock_guard<std::mutex> lock(mutex_);
        pool_.push(conn);
        cv_.notify_one();
    }
}

MySqlConnectionPool::~MySqlConnectionPool() {
    std::lock_guard<std::mutex> lock(mutex_);
    while (!pool_.empty()) {
        pool_.pop();
    }
}

} // namespace db
} // namespace common
