# 使用Ubuntu 22.04作为基础镜像
FROM ubuntu:22.04

# 设置环境变量
ENV DEBIAN_FRONTEND=noninteractive
ENV TZ=Asia/Shanghai

# 安装依赖
RUN apt-get update && apt-get install -y \
    clang \
    cmake \
    ninja-build \
    libssl-dev \
    libmysqlcppconn-dev \
    libhiredis-dev \
    libevent-dev \
    uuid-dev \
    nlohmann-json3-dev \
    libspdlog-dev \
    && rm -rf /var/lib/apt/lists/*

# 设置工作目录
WORKDIR /app

# 复制源代码
COPY . .

# 创建构建目录并编译
RUN mkdir -p build && cd build && \
    cmake -G Ninja .. && \
    ninja

# 暴露端口
EXPOSE 8080/tcp 8081/udp 8082/tcp 8083/tcp 8084/udp 8085/tcp 8086/tcp

# 设置启动命令（默认启动网关服）
CMD ["./build/gate_server"]
