#pragma once

#include <string>
#include <memory>

namespace common {
namespace log {

class Logger {
public:
    static Logger& getInstance();
    
    void init(const std::string& logFile = "game_server.log", 
              const std::string& logLevel = "info");
    
    void info(const std::string& message);
    void warn(const std::string& message);
    void error(const std::string& message);
    void debug(const std::string& message);
    
private:
    Logger() = default;
    ~Logger() = default;
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;
    
    class Impl;
    std::unique_ptr<Impl> pImpl_;
};

} // namespace log
} // namespace common

// 宏定义方便使用
#define LOG_INFO(msg) common::log::Logger::getInstance().info(msg)
#define LOG_WARN(msg) common::log::Logger::getInstance().warn(msg)
#define LOG_ERROR(msg) common::log::Logger::getInstance().error(msg)
#define LOG_DEBUG(msg) common::log::Logger::getInstance().debug(msg)
