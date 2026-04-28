#include "match_server.h"
#include "../common/log/logger.h"
#include "../common/db/mysql_pool.h"
#include "../common/db/redis_client.h"
#include <iostream>
#include <csignal>

static match::MatchServer* g_matchServer = nullptr;

void signalHandler(int sig) {
    LOG_INFO("Received signal: " + std::to_string(sig));
    if (g_matchServer) {
        g_matchServer->stop();
    }
}

int main() {
    // 初始化日志
    common::log::Logger::getInstance().init("match_server.log", "info");
    
    LOG_INFO("=== MatchServer Starting ===");
    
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
    
    // 创建匹配服
    match::MatchServer server;
    g_matchServer = &server;
    
    // 注册信号处理
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    
    // 启动服务
    uint16_t port = 8083;
    
    LOG_INFO("Starting MatchServer on port " + std::to_string(port));
    
    if (!server.start(port)) {
        LOG_ERROR("Failed to start MatchServer");
        return -1;
    }
    
    LOG_INFO("=== MatchServer Stopped ===");
    return 0;
}
