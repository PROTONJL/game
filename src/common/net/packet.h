#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace common {
namespace net {

// TCP消息头结构
struct TcpHeader {
    uint32_t totalLength;  // 消息总长度
    uint32_t messageId;    // 消息ID
    uint64_t uid;          // 用户ID
    
    static const size_t HEADER_SIZE = 16; // 4+4+8=16字节
};

// UDP帧数据结构（战斗帧）
struct UdpFrame {
    uint32_t frameSeq;           // 帧序号
    float positionX;             // X坐标
    float positionY;             // Y坐标
    float positionZ;             // Z坐标
    float rotationX;             // X旋转角
    float rotationY;             // Y旋转角
    uint8_t shootState;          // 射击状态
    
    static const size_t FRAME_SIZE = 29; // 4+12+8+1=25字节，但需要对齐
};

// 消息包类
class Packet {
public:
    Packet();
    Packet(uint32_t messageId, uint64_t uid, const std::string& body);
    
    // 序列化
    std::vector<uint8_t> serialize() const;
    
    // 反序列化
    bool deserialize(const uint8_t* data, size_t length);
    
    // Getters
    uint32_t getMessageId() const { return header_.messageId; }
    uint64_t getUid() const { return header_.uid; }
    std::string getBody() const { return body_; }
    uint32_t getTotalLength() const { return header_.totalLength; }
    
    // Setters
    void setMessageId(uint32_t messageId) { header_.messageId = messageId; }
    void setUid(uint64_t uid) { header_.uid = uid; }
    void setBody(const std::string& body) { 
        body_ = body;
        header_.totalLength = TcpHeader::HEADER_SIZE + body.size();
    }
    
private:
    TcpHeader header_;
    std::string body_;
};

} // namespace net
} // namespace common
