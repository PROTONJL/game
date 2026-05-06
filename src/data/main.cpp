#include "data_server.h"
#include "../common/log/logger.h"
#include "../common/db/mysql_pool.h"
#include "../common/db/redis_client.h"
#include "../common/db/redis_pool.h"
#include "../common/config/config_manager.h"
#include <iostream>
#include <csignal>
#include <vector>

static data::DataServer* g_dataServer = nullptr;

void signalHandler(int sig) {
    LOG_INFO("Received signal: " + std::to_string(sig));
    if (g_dataServer) {
        g_dataServer->stop();
    }
    // 优雅关闭连接池
    common::db::MySqlConnectionPool::getInstance().shutdown();
}

int main() {
    // 加载配置文件
    auto& config = common::config::ConfigManager::getInstance();
    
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
    std::string logFile = config.getString("log", "file", "data_server.log");
    common::log::Logger::getInstance().init(logFile, logLevel);
    
    LOG_INFO("=== DataServer Starting ===");
    if (configLoaded) {
        LOG_INFO("Config file loaded: " + usedConfigPath);
    } else {
        LOG_WARN("Running with default configuration");
    }
    
    // 初始化数据库连接池（从配置读取）
    try {
        std::string mysqlHost = config.getString("mysql", "host", "127.0.0.1");
        uint16_t mysqlPort = config.getPort("mysql", "port", 3306);
        std::string mysqlUser = config.getString("mysql", "user", "root");
        std::string mysqlPassword = config.getString("mysql", "password", "");
        std::string mysqlDatabase = config.getString("mysql", "database", "fps_game");
        
        LOG_INFO("Connecting to MySQL: " + mysqlHost + ":" + std::to_string(mysqlPort));
        
        // 使用新的连接池配置：初始5个，最大20个，空闲超时300秒
        common::db::MySqlConnectionPool::getInstance().init(
            mysqlHost, mysqlPort, mysqlUser, mysqlPassword, mysqlDatabase,
            5,   // initialSize
            20,  // maxSize
            300  // idleTimeout
        );
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to init MySQL pool: " + std::string(e.what()));
        return -1;
    }
    
    // 初始化Redis连接池（从配置读取）
    try {
        std::string redisHost = config.getString("redis", "host", "127.0.0.1");
        uint16_t redisPort = config.getPort("redis", "port", 6379);
        std::string redisPassword = config.getString("redis", "password", "");
        
        LOG_INFO("Connecting to Redis: " + redisHost + ":" + std::to_string(redisPort));
        
        // 使用新的Redis连接池：初始5个，最大20个，命令超时1秒
        common::cache::RedisConnectionPool::getInstance().init(
            redisHost, redisPort, redisPassword,
            5,    // initialSize
            20,   // maxSize
            1000  // commandTimeoutMs
        );
    } catch (const std::exception& e) {
        LOG_ERROR("Failed to init Redis pool: " + std::string(e.what()));
        return -1;
    }
    
    // 创建数据服
    data::DataServer server;
    g_dataServer = &server;
    
    // 注册信号处理
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    
    // 启动服务（从配置读取端口）
    uint16_t port = config.getPort("data", "port", 8086);
    
    LOG_INFO("Starting DataServer on port " + std::to_string(port));
    
    if (!server.start(port)) {
        LOG_ERROR("Failed to start DataServer");
        return -1;
    }
    
    LOG_INFO("=== DataServer Stopped ===");
    return 0;
}
