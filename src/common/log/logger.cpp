#include "logger.h"
#include <spdlog/spdlog.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>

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
    
    // 创建控制台输出
    auto consoleSink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    consoleSink->set_level(spdlog::level::info);
    
    // 创建文件输出
    auto fileSink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(logFile, true);
    fileSink->set_level(spdlog::level::debug);
    
    // 创建logger
    pImpl_->logger_ = std::make_shared<spdlog::logger>("game_server", 
                                                        spdlog::sinks_init_list{consoleSink, fileSink});
    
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
    
    // 设置日志格式
    spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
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
