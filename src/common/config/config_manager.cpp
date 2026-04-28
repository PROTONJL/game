#include "config_manager.h"
#include "../log/logger.h"
#include <cstdlib>
#include <cctype>

namespace common {
namespace config {

ConfigManager& ConfigManager::getInstance() {
    static ConfigManager instance;
    return instance;
}

bool ConfigManager::loadFromFile(const std::string& filename) {
    std::ifstream file(filename);
    if (!file.is_open()) {
        LOG_ERROR("Failed to open config file: " + filename);
        return false;
    }
    
    LOG_INFO("Loading config from: " + filename);
    
    std::string line;
    std::string currentSection;
    
    while (std::getline(file, line)) {
        // 去除首尾空格
        line = trim(line);
        
        // 跳过空行和注释
        if (line.empty() || line[0] == '#' || line[0] == ';') {
            continue;
        }
        
        // 检查是否是section头 [section]
        if (line[0] == '[' && line[line.size() - 1] == ']') {
            currentSection = line.substr(1, line.size() - 2);
            currentSection = trim(currentSection);
            continue;
        }
        
        // 解析key = value
        size_t equalPos = line.find('=');
        if (equalPos == std::string::npos) {
            LOG_WARN("Invalid config line: " + line);
            continue;
        }
        
        std::string key = trim(line.substr(0, equalPos));
        std::string value = trim(line.substr(equalPos + 1));
        
        // 移除行内注释
        size_t commentPos = value.find('#');
        if (commentPos != std::string::npos) {
            value = trim(value.substr(0, commentPos));
        }
        commentPos = value.find(';');
        if (commentPos != std::string::npos) {
            value = trim(value.substr(0, commentPos));
        }
        
        // 存储配置
        std::string fullKey = makeKey(currentSection, key);
        configData_[fullKey] = value;
    }
    
    file.close();
    LOG_INFO("Config file loaded: " + filename + ", total keys: " + 
             std::to_string(configData_.size()));
    return true;
}

std::string ConfigManager::getString(const std::string& section, const std::string& key, 
                                    const std::string& defaultValue) const {
    std::string fullKey = makeKey(section, key);
    
    // 先检查环境变量（优先级更高）
    std::string envVar = section + "_" + key;
    std::transform(envVar.begin(), envVar.end(), envVar.begin(), ::toupper);
    std::replace(envVar.begin(), envVar.end(), '.', '_');
    
    const char* envValue = std::getenv(envVar.c_str());
    if (envValue != nullptr && std::string(envValue) != "") {
        return std::string(envValue);
    }
    
    // 从配置文件获取
    auto it = configData_.find(fullKey);
    if (it != configData_.end()) {
        return it->second;
    }
    
    return defaultValue;
}

int ConfigManager::getInt(const std::string& section, const std::string& key, 
                         int defaultValue) const {
    std::string value = getString(section, key, "");
    if (value.empty()) {
        return defaultValue;
    }
    
    try {
        return std::stoi(value);
    } catch (const std::exception& e) {
        LOG_WARN("Invalid integer value for " + makeKey(section, key) + 
                ": " + value + ", using default: " + std::to_string(defaultValue));
        return defaultValue;
    }
}

unsigned int ConfigManager::getUInt(const std::string& section, const std::string& key, 
                                   unsigned int defaultValue) const {
    std::string value = getString(section, key, "");
    if (value.empty()) {
        return defaultValue;
    }
    
    try {
        return std::stoul(value);
    } catch (const std::exception& e) {
        LOG_WARN("Invalid unsigned integer value for " + makeKey(section, key) + 
                ": " + value + ", using default: " + std::to_string(defaultValue));
        return defaultValue;
    }
}

uint16_t ConfigManager::getPort(const std::string& section, const std::string& key, 
                               uint16_t defaultValue) const {
    unsigned int port = getUInt(section, key, defaultValue);
    if (port > 65535) {
        LOG_WARN("Port number out of range for " + makeKey(section, key) + 
                ": " + std::to_string(port) + ", using default: " + 
                std::to_string(defaultValue));
        return defaultValue;
    }
    return static_cast<uint16_t>(port);
}

bool ConfigManager::getBool(const std::string& section, const std::string& key, 
                           bool defaultValue) const {
    std::string value = getString(section, key, "");
    if (value.empty()) {
        return defaultValue;
    }
    
    // 转换为小写
    std::transform(value.begin(), value.end(), value.begin(), ::tolower);
    
    if (value == "true" || value == "yes" || value == "1" || value == "on") {
        return true;
    } else if (value == "false" || value == "no" || value == "0" || value == "off") {
        return false;
    }
    
    LOG_WARN("Invalid boolean value for " + makeKey(section, key) + 
            ": " + value + ", using default: " + (defaultValue ? "true" : "false"));
    return defaultValue;
}

bool ConfigManager::hasKey(const std::string& section, const std::string& key) const {
    std::string fullKey = makeKey(section, key);
    return configData_.find(fullKey) != configData_.end();
}

std::string ConfigManager::getFromEnv(const std::string& envVar, 
                                     const std::string& defaultValue) const {
    const char* value = std::getenv(envVar.c_str());
    if (value != nullptr && std::string(value) != "") {
        return std::string(value);
    }
    return defaultValue;
}

std::string ConfigManager::trim(const std::string& str) const {
    size_t start = str.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        return "";
    }
    size_t end = str.find_last_not_of(" \t\r\n");
    return str.substr(start, end - start + 1);
}

std::string ConfigManager::makeKey(const std::string& section, const std::string& key) const {
    if (section.empty()) {
        return key;
    }
    return section + "." + key;
}

} // namespace config
} // namespace common
