#pragma once

#include <string>
#include <unordered_map>
#include <fstream>
#include <sstream>
#include <algorithm>

namespace common {
namespace config {

class ConfigManager {
public:
    static ConfigManager& getInstance();
    
    // 加载配置文件
    bool loadFromFile(const std::string& filename);
    
    // 获取字符串配置
    std::string getString(const std::string& section, const std::string& key, 
                         const std::string& defaultValue = "") const;
    
    // 获取整数配置
    int getInt(const std::string& section, const std::string& key, 
              int defaultValue = 0) const;
    
    // 获取无符号整数配置
    unsigned int getUInt(const std::string& section, const std::string& key, 
                        unsigned int defaultValue = 0) const;
    
    // 获取短整数配置（端口号）
    uint16_t getPort(const std::string& section, const std::string& key, 
                    uint16_t defaultValue = 0) const;
    
    // 获取布尔配置
    bool getBool(const std::string& section, const std::string& key, 
                bool defaultValue = false) const;
    
    // 检查配置项是否存在
    bool hasKey(const std::string& section, const std::string& key) const;
    
    // 从环境变量获取配置（优先级高于配置文件）
    std::string getFromEnv(const std::string& envVar, const std::string& defaultValue = "") const;

private:
    ConfigManager() = default;
    ~ConfigManager() = default;
    ConfigManager(const ConfigManager&) = delete;
    ConfigManager& operator=(const ConfigManager&) = delete;
    
    // 去除字符串首尾空格
    std::string trim(const std::string& str) const;
    
    // 转换键名为section.key格式
    std::string makeKey(const std::string& section, const std::string& key) const;
    
    // 配置数据存储：key -> value
    std::unordered_map<std::string, std::string> configData_;
};

} // namespace config
} // namespace common
