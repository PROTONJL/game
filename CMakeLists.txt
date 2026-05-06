cmake_minimum_required(VERSION 3.15)
project(game_server LANGUAGES CXX)

# 设置C++标准
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 设置编译器选项
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wpedantic")
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wpedantic")
endif()

# 查找依赖库
find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)

# 查找libevent
pkg_check_modules(LIBEVENT REQUIRED libevent)
pkg_check_modules(LIBEVENT_PTHREADS REQUIRED libevent_pthreads)

# 尝试使用pkg-config查找MySQL（可选）
pkg_check_modules(MYSQLCPPCONN mysqlcppconn QUIET)

# 查找其他依赖
find_path(NLOHMANN_JSON_INCLUDE_DIR nlohmann/json.hpp
    PATHS /usr/include /usr/local/include
    PATH_SUFFIXES nlohmann
)

find_path(SPDLOG_INCLUDE_DIR spdlog/spdlog.h
    PATHS /usr/include /usr/local/include
)

find_path(HIREDIS_INCLUDE_DIR hiredis/hiredis.h
    PATHS /usr/include /usr/local/include
)

find_library(HIREDIS_LIB hiredis
    PATHS /usr/lib /usr/local/lib
)

# 查找MySQL依赖
find_path(MYSQL_INCLUDE_DIR 
    NAMES mysql_connection.h mysql/mysql.h
    PATHS /usr/include /usr/local/include /usr/include/mysql /usr/local/include/mysql
    PATH_SUFFIXES mysql cppconn
)

find_library(MYSQL_LIB 
    NAMES mysqlcppconn mysqlclient
    PATHS /usr/lib /usr/local/lib /usr/lib/x86_64-linux-gnu /usr/local/lib/x86_64-linux-gnu
)

# 包含目录
include_directories(
    ${CMAKE_SOURCE_DIR}/src
    ${LIBEVENT_INCLUDE_DIRS}
    ${NLOHMANN_JSON_INCLUDE_DIR}
    ${SPDLOG_INCLUDE_DIR}
    ${HIREDIS_INCLUDE_DIR}
    ${MYSQL_INCLUDE_DIR}
)

# 链接目录
link_directories(
    ${LIBEVENT_LIBRARY_DIRS}
)

# 公共库
add_library(common_lib STATIC
    src/common/log/logger.cpp
    src/common/net/packet.cpp
    src/common/net/connection_manager.cpp
    src/common/db/mysql_pool.cpp
    src/common/db/redis_client.cpp
    src/common/db/redis_pool.cpp
    src/common/utils/token.cpp
    src/common/config/config_manager.cpp
    src/common/security/password_hasher.cpp
)

target_link_libraries(common_lib
    ${LIBEVENT_LIBRARIES}
    ${LIBEVENT_PTHREADS_LIBRARIES}
    ${HIREDIS_LIB}
    ${MYSQL_LIB}
    crypt
    Threads::Threads
    uuid
    fmt
)

# 网关服
add_executable(gate_server
    src/gate/main.cpp
    src/gate/gate_server.cpp
)

target_link_libraries(gate_server
    common_lib
    ${LIBEVENT_LIBRARIES}
    ${LIBEVENT_PTHREADS_LIBRARIES}
    Threads::Threads
)

# 登录服
add_executable(login_server
    src/login/main.cpp
    src/login/login_server.cpp
)

target_link_libraries(login_server
    common_lib
    ${LIBEVENT_LIBRARIES}
    ${LIBEVENT_PTHREADS_LIBRARIES}
    Threads::Threads
)

# 匹配服
add_executable(match_server
    src/match/main.cpp
    src/match/match_server.cpp
)

target_link_libraries(match_server
    common_lib
    ${LIBEVENT_LIBRARIES}
    ${LIBEVENT_PTHREADS_LIBRARIES}
    Threads::Threads
)

# 逻辑服
add_executable(logic_server
    src/logic/main.cpp
    src/logic/logic_server.cpp
)

target_link_libraries(logic_server
    common_lib
    ${LIBEVENT_LIBRARIES}
    ${LIBEVENT_PTHREADS_LIBRARIES}
    Threads::Threads
)

# 数据服
add_executable(data_server
    src/data/main.cpp
    src/data/data_server.cpp
)

target_link_libraries(data_server
    common_lib
    ${LIBEVENT_LIBRARIES}
    ${LIBEVENT_PTHREADS_LIBRARIES}
    ${HIREDIS_LIB}
    ${MYSQL_LIB}
    Threads::Threads
)

# 安装规则
install(TARGETS gate_server login_server match_server logic_server data_server
    DESTINATION bin
)

install(DIRECTORY config/ DESTINATION etc/game_server)