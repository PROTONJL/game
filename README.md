# FPS双人对战联机游戏服务端

## 项目概述
基于C++17开发的双人FPS联机对战游戏服务端，采用分布式微服务架构，支持1000人同时在线。

## 技术栈
- **开发语言**: C++17
- **构建工具**: CMake + Ninja
- **网络库**: libevent
- **数据库**: MySQL 8.0 + Redis 7.0
- **序列化**: nlohmann/json
- **日志**: spdlog

## 项目结构
```
game_server/
├── CMakeLists.txt          # CMake构建配置
├── Dockerfile              # Docker镜像配置
├── config/                 # 配置文件
│   └── server.conf        # 服务器配置
├── deploy/                # K8s部署文件
│   ├── gate-server.yaml
│   ├── login-server.yaml
│   ├── match-server.yaml
│   ├── logic-server.yaml
│   └── data-server.yaml
├── docs/                  # 文档
│   └── init_database.sql # 数据库初始化脚本
└── src/                   # 源代码
    ├── common/            # 公共模块
    │   ├── log/          # 日志模块
    │   ├── net/          # 网络封装(TCP/UDP)
    │   ├── db/           # 数据库连接池
    │   ├── protocol/     # 协议定义
    │   └── utils/        # 工具类
    ├── gate/             # 网关服
    ├── login/            # 登录服
    ├── match/            # 匹配服
    ├── logic/            # 逻辑服
    └── data/             # 数据服
```

## 服务说明

### 1. 网关服 (GateServer)
- **端口**: TCP 8080, UDP 8081
- **功能**: 客户端接入、协议转发、负载均衡

### 2. 登录服 (LoginServer)
- **端口**: TCP 8082
- **功能**: 用户注册/登录、Token校验、身份认证

### 3. 匹配服 (MatchServer)
- **端口**: TCP 8083
- **功能**: 匹配队列管理、双人匹配、房间分配

### 4. 逻辑服 (LogicServer)
- **端口**: TCP 8085, UDP 8084
- **功能**: 房间战斗逻辑、UDP帧同步、战斗结算

### 5. 数据服 (DataServer)
- **端口**: TCP 8086
- **功能**: MySQL/Redis数据读写、战绩持久化

## 编译与运行

### 本地编译（Ubuntu）
```bash
# 安装依赖
sudo apt update
sudo apt install -y clang cmake ninja-build libssl-dev \
    libmysqlcppconn-dev libhiredis-dev libevent-dev \
    uuid-dev nlohmann-json3-dev

# 创建构建目录
mkdir build && cd build

# 配置并编译
cmake -G Ninja ..
ninja

# 运行服务
./gate_server
./login_server
./match_server
./logic_server
./data_server
```

### Docker部署
```bash
# 构建镜像
docker build -t fps-game/gate-server:latest .

# 运行容器
docker run -d --name gate-server -p 8080:8080 -p 8081:8081/udp fps-game/gate-server
```

### K8s部署
```bash
# 部署所有服务
kubectl apply -f deploy/

# 查看服务状态
kubectl get pods
kubectl get services
```

## 数据库初始化
```bash
mysql -u root -p < docs/init_database.sql
```

## 配置文件
编辑 `config/server.conf` 修改MySQL、Redis连接信息和各服务端口。

## 通信协议

### TCP协议格式
```
[消息总长度(4字节)][消息ID(4字节)][UID(8字节)][消息体(JSON)]
```

### UDP协议格式（战斗帧）
```
[帧序号(4字节)][玩家坐标(12字节)][旋转角(8字节)][射击状态(1字节)]
```

## 性能指标
- 并发连接: 1000 TCP + 1000 UDP
- 匹配延迟: <2s
- 战斗帧同步延迟: <30ms
- 房间承载: 500个双人房间

## 开发环境
- **本地**: Windows + CLion
- **远程**: Ubuntu 22.04 + Clang + Ninja
- **调试**: CLion远程调试

## 注意事项
1. 确保MySQL和Redis服务已启动
2. 首次运行需执行数据库初始化脚本
3. 修改配置文件中的数据库连接信息
4. 生产环境请使用K8s进行容器化部署
