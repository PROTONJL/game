#include "logger.h"
#include <spdlog/spdlog.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/async.h>

namespace common {
namespace log {

class Logger::Impl {
public:
    std::shared_ptr<spdlog::logger> logger_;
};

Logger& Logger::getInstance() {
    static Logger instance;
    return instance;
}

void Logger::init(const std::string& logFile, const std::string& logLevel) {
    pImpl_ = std::make_unique<Impl>();
    
    // 初始化spdlog异步模式
    // 队列大小8192，单线程后端
    spdlog::init_thread_pool(8192, 1);
    
    // 创建控制台输出
    auto consoleSink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    consoleSink->set_level(spdlog::level::info);
    
    // 创建异步轮转文件输出
    // 每个文件最大10MB，保留3个备份文件
    auto rotatingSink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
        logFile, 
        10 * 1024 * 1024,  // 10MB
        3                   // 保留3个备份
    );
    rotatingSink->set_level(spdlog::level::debug);
    
    // 创建异步logger
    pImpl_->logger_ = std::make_shared<spdlog::async_logger>(
        "game_server",
        spdlog::sinks_init_list{consoleSink, rotatingSink},
        spdlog::thread_pool(),
        spdlog::async_overflow_policy::block  // 队列满时阻塞
    );
    
    // 设置日志级别
    if (logLevel == "debug") {
        pImpl_->logger_->set_level(spdlog::level::debug);
    } else if (logLevel == "warn") {
        pImpl_->logger_->set_level(spdlog::level::warn);
    } else if (logLevel == "error") {
        pImpl_->logger_->set_level(spdlog::level::err);
    } else {
        pImpl_->logger_->set_level(spdlog::level::info);
    }
    
    // 设置为默认logger
    spdlog::register_logger(pImpl_->logger_);
    spdlog::set_default_logger(pImpl_->logger_);
    
    // 设置日志格式 (添加线程ID、文件名、行号)
    spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] [thread %t] %v");
}

void Logger::info(const std::string& message) {
    if (pImpl_ && pImpl_->logger_) {
        pImpl_->logger_->info(message);
    }
}

void Logger::warn(const std::string& message) {
    if (pImpl_ && pImpl_->logger_) {
        pImpl_->logger_->warn(message);
    }
}

void Logger::error(const std::string& message) {
    if (pImpl_ && pImpl_->logger_) {
        pImpl_->logger_->error(message);
    }
}

void Logger::debug(const std::string& message) {
    if (pImpl_ && pImpl_->logger_) {
        pImpl_->logger_->debug(message);
    }
}

} // namespace log
} // namespace common
