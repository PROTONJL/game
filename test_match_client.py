#!/usr/bin/env python3
"""
匹配服务器测试客户端
"""

import socket
import struct
import json
import sys
import time

class MatchClient:
    def __init__(self, host='127.0.0.1', port=8083):
        self.host = host
        self.port = port
        self.sock = None
    
    def connect(self):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.connect((self.host, self.port))
        print(f"Connected to {self.host}:{self.port}")
    
    def send_packet(self, message_id, uid, body):
        """发送数据包"""
        body_bytes = body.encode('utf-8') if isinstance(body, str) else body
        total_length = 16 + len(body_bytes)
        header = struct.pack('<IIQ', total_length, message_id, uid)
        self.sock.sendall(header + body_bytes)
        print(f"Sent packet: msg_id={message_id}, uid={uid}")
    
    def receive_packet(self, timeout=5):
        """接收数据包"""
        self.sock.settimeout(timeout)
        try:
            header_data = self._recv_exact(16)
            if not header_data:
                return None
            
            total_length, message_id, uid = struct.unpack('<IIQ', header_data)
            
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
        except socket.timeout:
            print("Receive timeout")
            return None
    
    def _recv_exact(self, num_bytes):
        """精确接收指定字节数"""
        data = b''
        while len(data) < num_bytes:
            chunk = self.sock.recv(num_bytes - len(data))
            if not chunk:
                return None
            data += chunk
        return data
    
    def request_match(self, uid):
        """请求匹配"""
        body = json.dumps({"uid": uid})
        # MATCH_REQUEST = 2001
        self.send_packet(2001, uid, body)
        
        response = self.receive_packet()
        if response:
            print(f"Match response: {response['body']}")
            return json.loads(response['body'])
        return None
    
    def cancel_match(self, uid):
        """取消匹配"""
        body = json.dumps({"uid": uid})
        # MATCH_CANCEL = 2003
        self.send_packet(2003, uid, body)
        
        response = self.receive_packet()
        if response:
            print(f"Cancel response: {response['body']}")
            return json.loads(response['body'])
        return None
    
    def close(self):
        if self.sock:
            self.sock.close()
            print("Connection closed")

def test_single_player():
    """测试单个玩家匹配"""
    print("\n=== Test 1: Single Player Match Request ===")
    client = MatchClient(host='127.0.0.1', port=8083)
    
    try:
        client.connect()
        result = client.request_match(uid=1)
        
        if result and result.get('code') == 0:
            print("✓ Match request successful")
        else:
            print(f"✗ Match request failed: {result}")
    finally:
        client.close()

def test_two_players_match():
    """测试两个玩家匹配"""
    print("\n=== Test 2: Two Players Match ===")
    
    # 使用数据库中真实存在的用户ID（uid=4 和 uid=5）
    uid1 = 4
    uid2 = 5
    
    # 玩家1
    client1 = MatchClient(host='127.0.0.1', port=8083)
    client1.connect()
    
    # 玩家2
    client2 = MatchClient(host='127.0.0.1', port=8083)
    client2.connect()
    
    try:
        # 玩家1请求匹配
        print(f"Player {uid1} requesting match...")
        client1.send_packet(2001, uid1, json.dumps({"uid": uid1}))
        
        # 等待一小段时间，确保第一个请求被处理
        time.sleep(0.5)
        
        # 玩家2请求匹配
        print(f"Player {uid2} requesting match...")
        client2.send_packet(2001, uid2, json.dumps({"uid": uid2}))
        
        # 等待匹配结果
        print("Waiting for match result...")
        
        # 尝试接收多个消息
        print("Checking for room assignment...")
        room_assigned_1 = False
        room_assigned_2 = False
        
        # 最多等待10秒
        start_time = time.time()
        while time.time() - start_time < 10:
            if not room_assigned_1:
                resp1 = client1.receive_packet(timeout=1)
                if resp1:
                    print(f"Player {uid1} received (msg_id={resp1['message_id']}): {resp1['body']}")
                    if resp1['message_id'] == 2004:  # ROOM_ASSIGNED
                        room_assigned_1 = True
            
            if not room_assigned_2:
                resp2 = client2.receive_packet(timeout=1)
                if resp2:
                    print(f"Player {uid2} received (msg_id={resp2['message_id']}): {resp2['body']}")
                    if resp2['message_id'] == 2004:  # ROOM_ASSIGNED
                        room_assigned_2 = True
            
            if room_assigned_1 and room_assigned_2:
                break
        
        if room_assigned_1 and room_assigned_2:
            print("✓ Both players matched successfully!")
        else:
            print(f"✗ Match incomplete - Player{uid1} got ROOM_ASSIGNED: {room_assigned_1}, Player{uid2} got ROOM_ASSIGNED: {room_assigned_2}")
    
    finally:
        client1.close()
        client2.close()

def test_cancel_match():
    """测试取消匹配"""
    print("\n=== Test 3: Cancel Match ===")
    client = MatchClient(host='127.0.0.1', port=8083)
    
    try:
        client.connect()
        
        # 先请求匹配
        client.request_match(uid=3)
        time.sleep(1)
        
        # 然后取消
        result = client.cancel_match(uid=3)
        
        if result and result.get('code') == 0:
            print("✓ Match cancelled successfully")
        else:
            print(f"✗ Cancel failed: {result}")
    finally:
        client.close()

def main():
    if len(sys.argv) > 1:
        test_name = sys.argv[1]
        
        if test_name == 'single':
            test_single_player()
        elif test_name == 'two':
            test_two_players_match()
        elif test_name == 'cancel':
            test_cancel_match()
        else:
            print(f"Unknown test: {test_name}")
            print("Usage: python3 test_match_client.py [single|two|cancel]")
    else:
        # 运行所有测试
        test_single_player()
        time.sleep(1)
        test_cancel_match()
        time.sleep(1)
        test_two_players_match()

if __name__ == '__main__':
    main()
