#include "packet.h"
#include <cstring>
#include <stdexcept>

namespace common {
namespace net {

Packet::Packet() {
    header_.totalLength = TcpHeader::HEADER_SIZE;
    header_.messageId = 0;
    header_.uid = 0;
}

Packet::Packet(uint32_t messageId, uint64_t uid, const std::string& body)
    : header_{static_cast<uint32_t>(TcpHeader::HEADER_SIZE + body.size()), messageId, uid},
      body_(body) {
}

std::vector<uint8_t> Packet::serialize() const {
    std::vector<uint8_t> data(header_.totalLength);
    
    // 序列化消息头（小端序）
    size_t offset = 0;
    
    // totalLength (4 bytes)
    data[offset++] = static_cast<uint8_t>(header_.totalLength & 0xFF);
    data[offset++] = static_cast<uint8_t>((header_.totalLength >> 8) & 0xFF);
    data[offset++] = static_cast<uint8_t>((header_.totalLength >> 16) & 0xFF);
    data[offset++] = static_cast<uint8_t>((header_.totalLength >> 24) & 0xFF);
    
    // messageId (4 bytes)
    data[offset++] = static_cast<uint8_t>(header_.messageId & 0xFF);
    data[offset++] = static_cast<uint8_t>((header_.messageId >> 8) & 0xFF);
    data[offset++] = static_cast<uint8_t>((header_.messageId >> 16) & 0xFF);
    data[offset++] = static_cast<uint8_t>((header_.messageId >> 24) & 0xFF);
    
    // uid (8 bytes)
    for (int i = 0; i < 8; ++i) {
        data[offset++] = static_cast<uint8_t>((header_.uid >> (i * 8)) & 0xFF);
    }
    
    // 序列化消息体
    if (!body_.empty()) {
        std::memcpy(&data[offset], body_.data(), body_.size());
    }
    
    return data;
}

bool Packet::deserialize(const uint8_t* data, size_t length) {
    if (length < TcpHeader::HEADER_SIZE) {
        return false;
    }
    
    size_t offset = 0;
    
    // 反序列化totalLength
    header_.totalLength = 0;
    for (int i = 0; i < 4; ++i) {
        header_.totalLength |= (static_cast<uint32_t>(data[offset++]) << (i * 8));
    }
    
    // 验证长度
    if (header_.totalLength < TcpHeader::HEADER_SIZE || header_.totalLength > length) {
        return false;
    }
    
    // 反序列化messageId
    header_.messageId = 0;
    for (int i = 0; i < 4; ++i) {
        header_.messageId |= (static_cast<uint32_t>(data[offset++]) << (i * 8));
    }
    
    // 反序列化uid
    header_.uid = 0;
    for (int i = 0; i < 8; ++i) {
        header_.uid |= (static_cast<uint64_t>(data[offset++]) << (i * 8));
    }
    
    // 反序列化消息体
    size_t bodyLength = header_.totalLength - TcpHeader::HEADER_SIZE;
    if (bodyLength > 0) {
        body_.assign(reinterpret_cast<const char*>(&data[offset]), bodyLength);
    } else {
        body_.clear();
    }
    
    return true;
}

} // namespace net
} // namespace common
