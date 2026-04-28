#!/usr/bin/env python3
"""
简单的TCP测试客户端，用于测试游戏服务器
"""

import socket
import struct
import json
import sys

class GameClient:
    def __init__(self, host='127.0.0.1', port=8082):
        self.host = host
        self.port = port
        self.sock = None
    
    def connect(self):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.connect((self.host, self.port))
        print(f"Connected to {self.host}:{self.port}")
    
    def send_packet(self, message_id, uid, body):
        """发送数据包"""
        # 序列化消息体
        body_bytes = body.encode('utf-8') if isinstance(body, str) else body
        
        # 构建消息头 (totalLength + messageId + uid)
        total_length = 16 + len(body_bytes)  # 4 + 4 + 8 + body
        header = struct.pack('<IIQ', total_length, message_id, uid)
        
        # 发送数据
        self.sock.sendall(header + body_bytes)
        print(f"Sent packet: msg_id={message_id}, uid={uid}, body={body}")
    
    def receive_packet(self):
        """接收数据包"""
        # 读取消息头 (16字节)
        header_data = self._recv_exact(16)
        if not header_data:
            return None
        
        total_length, message_id, uid = struct.unpack('<IIQ', header_data)
        
        # 读取消息体
        body_length = total_length - 16
        if body_length > 0:
            body_data = self._recv_exact(body_length)
            body = body_data.decode('utf-8') if body_data else ""
        else:
            body = ""
        
        return {
            'message_id': message_id,
            'uid': uid,
            'body': body
        }
    
    def _recv_exact(self, num_bytes):
        """精确接收指定字节数"""
        data = b''
        while len(data) < num_bytes:
            chunk = self.sock.recv(num_bytes - len(data))
            if not chunk:
                return None
            data += chunk
        return data
    
    def register(self, username, password, email):
        """注册用户"""
        body = json.dumps({
            "username": username,
            "password": password,
            "email": email
        })
        self.send_packet(1003, 0, body)  # REGISTER_REQUEST
        
        response = self.receive_packet()
        if response:
            print(f"Register response: {response['body']}")
            return json.loads(response['body'])
        return None
    
    def login(self, username, password):
        """登录"""
        body = json.dumps({
            "username": username,
            "password": password
        })
        self.send_packet(1001, 0, body)  # LOGIN_REQUEST
        
        response = self.receive_packet()
        if response:
            print(f"Login response: {response['body']}")
            return json.loads(response['body'])
        return None
    
    def close(self):
        if self.sock:
            self.sock.close()
            print("Connection closed")

def main():
    if len(sys.argv) < 2:
        print("Usage:")
        print("  python3 test_login_client.py register <username> <password> <email>")
        print("  python3 test_login_client.py login <username> <password>")
        sys.exit(1)
    
    action = sys.argv[1]
    client = GameClient(host='127.0.0.1', port=8082)
    
    try:
        client.connect()
        
        if action == 'register':
            if len(sys.argv) != 5:
                print("Usage: python3 test_login_client.py register <username> <password> <email>")
                sys.exit(1)
            username, password, email = sys.argv[2], sys.argv[3], sys.argv[4]
            result = client.register(username, password, email)
            if result and result.get('code') == 0:
                print(f"✓ Registration successful! UID: {result.get('uid')}")
            else:
                print(f"✗ Registration failed: {result}")
        
        elif action == 'login':
            if len(sys.argv) != 4:
                print("Usage: python3 test_login_client.py login <username> <password>")
                sys.exit(1)
            username, password = sys.argv[2], sys.argv[3]
            result = client.login(username, password)
            if result and result.get('code') == 0:
                print(f"✓ Login successful! Token: {result.get('token')[:20]}...")
            else:
                print(f"✗ Login failed: {result}")
        
        else:
            print(f"Unknown action: {action}")
    
    finally:
        client.close()

if __name__ == '__main__':
    main()
