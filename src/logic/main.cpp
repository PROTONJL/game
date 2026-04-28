#include "logic_server.h"
#include "../common/log/logger.h"
#include "../common/db/mysql_pool.h"
#include <iostream>
#include <csignal>

static logic::LogicServer* g_logicServer = nullptr;

void signalHandler(int sig) {
    LOG_INFO("Received signal: " + std::to_string(sig));
    if (g_logicServer) {
        g_logicServer->stop();
    }
}

int main() {
    // 初始化日志
    common::log::Logger::getInstance().init("logic_server.log", "info");
    
    LOG_INFO("=== LogicServer Starting ===");
    
    // 初始化数据库连接池
    try {
        common::db::MySqlConnectionPool::getInstance().init(
            "127.0.0.1", 3306, "root", "123456", "fps_game", 10);
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to init MySQL pool: " + std::string(e.what()));
        return -1;
    }
    
    // 创建逻辑服
    logic::LogicServer server;
    g_logicServer = &server;
    
    // 注册信号处理
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    
    // 启动服务
    uint16_t tcpPort = 8085;
    uint16_t udpPort = 8084;
    
    LOG_INFO("Starting LogicServer on TCP:" + std::to_string(tcpPort) + 
             " UDP:" + std::to_string(udpPort));
    
    if (!server.start(tcpPort, udpPort)) {
        LOG_ERROR("Failed to start LogicServer");
        return -1;
    }
    
    LOG_INFO("=== LogicServer Stopped ===");
    return 0;
}
