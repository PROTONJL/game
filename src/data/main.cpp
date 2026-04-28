#include "data_server.h"
#include "../common/log/logger.h"
#include "../common/db/mysql_pool.h"
#include "../common/db/redis_client.h"
#include <iostream>
#include <csignal>

static data::DataServer* g_dataServer = nullptr;

void signalHandler(int sig) {
    LOG_INFO("Received signal: " + std::to_string(sig));
    if (g_dataServer) {
        g_dataServer->stop();
    }
}

int main() {
    // 初始化日志
    common::log::Logger::getInstance().init("data_server.log", "info");
    
    LOG_INFO("=== DataServer Starting ===");
    
    // 初始化数据库连接池
    try {
        common::db::MySqlConnectionPool::getInstance().init(
            "127.0.0.1", 3306, "root", "123456", "fps_game", 10);
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to init MySQL pool: " + std::string(e.what()));
        return -1;
    }
    
    // 初始化Redis
    try {
        common::cache::RedisClient::getInstance().init("127.0.0.1", 6379, "");
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to init Redis: " + std::string(e.what()));
        return -1;
    }
    
    // 创建数据服
    data::DataServer server;
    g_dataServer = &server;
    
    // 注册信号处理
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    
    // 启动服务
    uint16_t port = 8086;
    
    LOG_INFO("Starting DataServer on port " + std::to_string(port));
    
    if (!server.start(port)) {
        LOG_ERROR("Failed to start DataServer");
        return -1;
    }
    
    LOG_INFO("=== DataServer Stopped ===");
    return 0;
}
