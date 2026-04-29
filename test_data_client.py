#!/usr/bin/env python3
"""
数据服务器测试客户端
"""

import socket
import struct
import json
import sys

class DataClient:
    def __init__(self, host='127.0.0.1', port=8086):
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
    
    def query_profile(self, requester_uid, query_uid):
        """查询用户资料"""
        body = json.dumps({"uid": query_uid})
        # QUERY_PROFILE = 4001
        self.send_packet(4001, requester_uid, body)
        
        response = self.receive_packet()
        if response:
            print(f"Profile response: {response['body']}")
            return json.loads(response['body'])
        return None
    
    def update_stats(self, requester_uid, player_uid, is_winner, kills, deaths):
        """更新玩家统计"""
        body = json.dumps({
            "uid": player_uid,
            "is_winner": is_winner,
            "kills": kills,
            "deaths": deaths
        })
        # UPDATE_STATS = 4003
        self.send_packet(4003, requester_uid, body)
        
        response = self.receive_packet()
        if response:
            print(f"Update stats response: {response['body']}")
            return json.loads(response['body'])
        return None
    
    def close(self):
        if self.sock:
            self.sock.close()
            print("Connection closed")

def test_query_profile():
    """测试查询用户资料"""
    print("\n=== Test 1: Query User Profile ===")
    client = DataClient(host='127.0.0.1', port=8086)
    
    try:
        client.connect()
        
        # 查询用户1的资料
        result = client.query_profile(requester_uid=1, query_uid=1)
        
        if result and result.get('code') == 0:
            print("✓ Profile query successful")
            data = result.get('data', {})
            print(f"  Username: {data.get('username')}")
            print(f"  Nickname: {data.get('nickname')}")
            print(f"  Level: {data.get('level')}")
            print(f"  Wins: {data.get('wins')}, Losses: {data.get('losses')}")
        else:
            print(f"✗ Query failed: {result}")
    finally:
        client.close()

def test_update_stats():
    """测试更新玩家统计"""
    print("\n=== Test 2: Update Player Stats ===")
    client = DataClient(host='127.0.0.1', port=8086)
    
    try:
        client.connect()
        
        # 模拟玩家1赢得比赛，击杀10，死亡3
        result = client.update_stats(
            requester_uid=1,
            player_uid=1,
            is_winner=True,
            kills=10,
            deaths=3
        )
        
        if result and result.get('code') == 0:
            print("✓ Stats updated successfully")
        else:
            print(f"✗ Update failed: {result}")
        
        # 再次查询资料，验证更新
        print("\nVerifying update...")
        profile_result = client.query_profile(requester_uid=1, query_uid=1)
        
        if profile_result and profile_result.get('code') == 0:
            data = profile_result.get('data', {})
            print(f"  Updated Wins: {data.get('wins')}")
            print(f"  Updated Kills: {data.get('kills')}")
            print(f"  Updated Deaths: {data.get('deaths')}")
            print(f"  Updated Rank Score: {data.get('rank_score')}")
    finally:
        client.close()

def test_cache():
    """测试Redis缓存"""
    print("\n=== Test 3: Redis Cache ===")
    client = DataClient(host='127.0.0.1', port=8086)
    
    try:
        client.connect()
        
        # 第一次查询（从数据库）
        print("First query (from database)...")
        result1 = client.query_profile(requester_uid=1, query_uid=1)
        
        # 第二次查询（应该从缓存）
        print("\nSecond query (should be from cache)...")
        result2 = client.query_profile(requester_uid=1, query_uid=1)
        
        if result1 and result2:
            print("✓ Both queries successful")
            print("  Check server logs for cache hit/miss info")
    finally:
        client.close()

def main():
    if len(sys.argv) > 1:
        test_name = sys.argv[1]
        
        if test_name == 'query':
            test_query_profile()
        elif test_name == 'update':
            test_update_stats()
        elif test_name == 'cache':
            test_cache()
        else:
            print(f"Unknown test: {test_name}")
            print("Usage: python3 test_data_client.py [query|update|cache]")
    else:
        # 运行所有测试
        test_query_profile()
        test_update_stats()
        test_cache()

if __name__ == '__main__':
    main()
