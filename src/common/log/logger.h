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

// 宏定义方便使用 (支持文件名和行号)
#define LOG_INFO(msg) common::log::Logger::getInstance().info("[" __FILE__ ":" STRINGIFY(__LINE__) "] " msg)
#define LOG_WARN(msg) common::log::Logger::getInstance().warn("[" __FILE__ ":" STRINGIFY(__LINE__) "] " msg)
#define LOG_ERROR(msg) common::log::Logger::getInstance().error("[" __FILE__ ":" STRINGIFY(__LINE__) "] " msg)
#define LOG_DEBUG(msg) common::log::Logger::getInstance().debug("[" __FILE__ ":" STRINGIFY(__LINE__) "] " msg)

// 辅助宏
#define STRINGIFY(x) STRINGIFY_HELPER(x)
#define STRINGIFY_HELPER(x) #x
