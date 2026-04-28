#include "gate_server.h"
#include "../common/log/logger.h"
#include "../common/config/config_manager.h"
#include <iostream>
#include <csignal>
#include <vector>

static gate::GateServer* g_gateServer = nullptr;

void signalHandler(int sig) {
    LOG_INFO("Received signal: " + std::to_string(sig));
    if (g_gateServer) {
        g_gateServer->stop();
    }
}

int main() {
    // 加载配置文件
    auto& config = common::config::ConfigManager::getInstance();
    
    // 尝试多个可能的配置文件路径
    std::vector<std::string> configPaths = {
        "config/server.conf",
        "../config/server.conf",
        "../../config/server.conf",
        "/home/acjl/game_server/config/server.conf"
    };
    
    bool configLoaded = false;
    std::string usedConfigPath;
    
    for (const auto& path : configPaths) {
        if (config.loadFromFile(path)) {
            configLoaded = true;
            usedConfigPath = path;
            break;
        }
    }
    
    if (!configLoaded) {
        std::cerr << "Warning: Failed to load config file from any path, using defaults" << std::endl;
    }
    
    // 初始化日志（从配置读取）
    std::string logLevel = config.getString("log", "level", "info");
    std::string logFile = config.getString("log", "file", "gate_server.log");
    common::log::Logger::getInstance().init(logFile, logLevel);
    
    LOG_INFO("=== GateServer Starting ===");
    if (configLoaded) {
        LOG_INFO("Config file loaded: " + usedConfigPath);
    } else {
        LOG_WARN("Running with default configuration");
    }
    
    // 创建网关服
    gate::GateServer server;
    g_gateServer = &server;
    
    // 注册信号处理
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    
    // 启动服务（从配置读取端口）
    uint16_t tcpPort = config.getPort("gate", "tcp_port", 8080);
    uint16_t udpPort = config.getPort("gate", "udp_port", 8081);
    
    LOG_INFO("Starting GateServer on TCP:" + std::to_string(tcpPort) + 
             " UDP:" + std::to_string(udpPort));
    
    if (!server.start(tcpPort, udpPort)) {
        LOG_ERROR("Failed to start GateServer");
        return -1;
    }
    
    LOG_INFO("=== GateServer Stopped ===");
    return 0;
}
