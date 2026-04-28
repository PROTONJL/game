# FPS双人对战联机游戏服务端 - 构建说明

## 项目概述
本项目是一个基于C++20开发的分布式FPS游戏服务端，采用微服务架构，包含5个独立的服务。

## 系统要求

### Ubuntu 22.04依赖安装
```bash
sudo apt update
sudo apt install -y clang cmake ninja-build libssl-dev \
    libmysqlcppconn-dev libhiredis-dev libevent-dev \
    uuid-dev nlohmann-json3-dev libspdlog-dev
```

### Windows (使用WSL或远程Linux服务器)
建议使用CLion远程开发功能连接到Ubuntu服务器进行编译。

## 编译步骤

### 1. 创建构建目录
```bash
cd game_server
mkdir build
cd build
```

### 2. 配置CMake
```bash
cmake -G Ninja ..
```

### 3. 编译
```bash
ninja
```

编译完成后，将在build目录下生成以下可执行文件：
- `gate_server` - 网关服
- `login_server` - 登录服
- `match_server` - 匹配服
- `logic_server` - 逻辑服
- `data_server` - 数据服

## 运行前准备

### 1. 数据库设置
```bash
# 初始化数据库
mysql -u root -p < docs/init_database.sql
```

### 2. 配置文件
编辑 `config/server.conf`，修改以下配置：
- MySQL连接信息（host, port, user, password）
- Redis连接信息（host, port, password）
- 各服务端口（如需要）

### 3. 启动Redis
```bash
redis-server
```

## 运行服务

每个服务需要单独启动，建议按以下顺序：

```bash
# 1. 启动数据服
./data_server

# 2. 启动登录服
./login_server

# 3. 启动匹配服
./match_server

# 4. 启动逻辑服
./logic_server

# 5. 启动网关服
./gate_server
```

## Docker部署

### 构建镜像
```bash
docker build -t fps-game/gate-server:latest .
docker build -t fps-game/login-server:latest .
docker build -t fps-game/match-server:latest .
docker build -t fps-game/logic-server:latest .
docker build -t fps-game/data-server:latest .
```

注意：需要为每个服务创建单独的Dockerfile或使用多阶段构建。

### 运行容器
```bash
docker run -d --name gate-server -p 8080:8080 -p 8081:8081/udp fps-game/gate-server
docker run -d --name login-server -p 8082:8082 fps-game/login-server
docker run -d --name match-server -p 8083:8083 fps-game/match-server
docker run -d --name logic-server -p 8085:8085 -p 8084:8084/udp fps-game/logic-server
docker run -d --name data-server -p 8086:8086 fps-game/data-server
```

## K8s部署

### 部署所有服务
```bash
kubectl apply -f deploy/
```

### 查看服务状态
```bash
kubectl get pods
kubectl get services
```

### 查看日志
```bash
kubectl logs -f deployment/gate-server
kubectl logs -f deployment/login-server
kubectl logs -f deployment/match-server
kubectl logs -f deployment/logic-server
kubectl logs -f deployment/data-server
```

## 常见问题

### 1. 编译错误：找不到头文件
确保已安装所有依赖包，并检查CMake输出确认所有库都被正确找到。

### 2. 运行时错误：无法连接数据库
- 检查MySQL服务是否运行
- 确认config/server.conf中的数据库配置正确
- 确认数据库已初始化

### 3. 运行时错误：无法连接Redis
- 检查Redis服务是否运行
- 确认config/server.conf中的Redis配置正确

### 4. 端口被占用
修改config/server.conf中的端口配置，或停止占用端口的其他进程。

## 开发调试

### CLion远程调试
1. 在CLion中配置远程SSH连接
2. 设置远程工具链
3. 配置远程CMake和GDB
4. 像本地项目一样进行调试

### 日志查看
每个服务会在当前目录生成日志文件：
- gate_server.log
- login_server.log
- match_server.log
- logic_server.log
- data_server.log

## 性能优化建议

1. **数据库连接池**: 根据实际负载调整pool_size
2. **服务副本数**: 在K8s中根据CPU和内存使用情况调整replicas
3. **资源限制**: 在K8s配置中合理设置requests和limits
4. **网络优化**: 使用NodePort或LoadBalancer类型服务减少网络跳数

## 监控和运维

建议集成以下监控方案：
- Prometheus + Grafana for metrics
- ELK Stack for log aggregation
- Jaeger for distributed tracing

## 下一步工作

1. 实现服务间通信的RPC框架
2. 添加服务发现和负载均衡
3. 实现配置中心
4. 添加健康检查和自动恢复
5. 完善单元测试和集成测试
6. 添加性能基准测试
