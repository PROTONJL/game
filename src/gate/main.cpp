#include "gate_server.h"
#include "../common/log/logger.h"
#include <iostream>
#include <csignal>

static gate::GateServer* g_gateServer = nullptr;

void signalHandler(int sig) {
    LOG_INFO("Received signal: " + std::to_string(sig));
    if (g_gateServer) {
        g_gateServer->stop();
    }
}

int main() {
    // 初始化日志
    common::log::Logger::getInstance().init("gate_server.log", "info");
    
    LOG_INFO("=== GateServer Starting ===");
    
    // 创建网关服
    gate::GateServer server;
    g_gateServer = &server;
    
    // 注册信号处理
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    
    // 启动服务
    uint16_t tcpPort = 8080;
    uint16_t udpPort = 8081;
    
    LOG_INFO("Starting GateServer on TCP:" + std::to_string(tcpPort) + 
             " UDP:" + std::to_string(udpPort));
    
    if (!server.start(tcpPort, udpPort)) {
        LOG_ERROR("Failed to start GateServer");
        return -1;
    }
    
    LOG_INFO("=== GateServer Stopped ===");
    return 0;
}
