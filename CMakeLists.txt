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

# 使用pkg-config查找MySQL
pkg_check_modules(MYSQLCPPCONN QUIET mysqlcppconn)

# 查找fmt库（spdlog的依赖）
pkg_check_modules(FMT QUIET fmt)
if(NOT FMT_FOUND)
    find_path(FMT_INCLUDE_DIR fmt/core.h
        PATHS /usr/include /usr/local/include
    )
    find_library(FMT_LIB fmt
        PATHS /usr/lib /usr/local/lib /usr/lib/x86_64-linux-gnu /usr/local/lib/x86_64-linux-gnu
    )
    if(FMT_INCLUDE_DIR AND FMT_LIB)
        set(FMT_FOUND TRUE)
        set(FMT_INCLUDE_DIRS ${FMT_INCLUDE_DIR})
        set(FMT_LIBRARIES ${FMT_LIB})
    endif()
endif()

# 查找spdlog（依赖fmt）
pkg_check_modules(SPDLOG QUIET spdlog)
if(NOT SPDLOG_FOUND)
    find_path(SPDLOG_INCLUDE_DIR spdlog/spdlog.h
        PATHS /usr/include /usr/local/include
    )
    find_library(SPDLOG_LIB spdlog
        PATHS /usr/lib /usr/local/lib /usr/lib/x86_64-linux-gnu /usr/local/lib/x86_64-linux-gnu
    )
    if(SPDLOG_INCLUDE_DIR AND SPDLOG_LIB)
        set(SPDLOG_FOUND TRUE)
        set(SPDLOG_INCLUDE_DIRS ${SPDLOG_INCLUDE_DIR})
        set(SPDLOG_LIBRARIES ${SPDLOG_LIB})
    endif()
endif()

# 查找nlohmann-json
pkg_check_modules(NLOHMANN_JSON QUIET nlohmann_json)
if(NOT NLOHMANN_JSON_FOUND)
    find_path(NLOHMANN_JSON_INCLUDE_DIR nlohmann/json.hpp
        PATHS /usr/include /usr/local/include
        PATH_SUFFIXES nlohmann
    )
    if(NLOHMANN_JSON_INCLUDE_DIR)
        set(NLOHMANN_JSON_FOUND TRUE)
        set(NLOHMANN_JSON_INCLUDE_DIRS ${NLOHMANN_JSON_INCLUDE_DIR})
    endif()
endif()

# 查找hiredis
pkg_check_modules(HIREDIS QUIET hiredis)
if(NOT HIREDIS_FOUND)
    find_path(HIREDIS_INCLUDE_DIR hiredis/hiredis.h
        PATHS /usr/include /usr/local/include
    )
    find_library(HIREDIS_LIB hiredis
        PATHS /usr/lib /usr/local/lib /usr/lib/x86_64-linux-gnu /usr/local/lib/x86_64-linux-gnu
    )
    if(HIREDIS_INCLUDE_DIR AND HIREDIS_LIB)
        set(HIREDIS_FOUND TRUE)
        set(HIREDIS_INCLUDE_DIRS ${HIREDIS_INCLUDE_DIR})
        set(HIREDIS_LIBRARIES ${HIREDIS_LIB})
    endif()
endif()

# 查找MySQL依赖
if(NOT MYSQLCPPCONN_FOUND)
    find_path(MYSQL_INCLUDE_DIR 
        NAMES mysql_connection.h mysql/mysql.h
        PATHS /usr/include /usr/local/include /usr/include/mysql /usr/local/include/mysql
        PATH_SUFFIXES mysql cppconn
    )

    find_library(MYSQL_LIB 
        NAMES mysqlcppconn mysqlclient
        PATHS /usr/lib /usr/local/lib /usr/lib/x86_64-linux-gnu /usr/local/lib/x86_64-linux-gnu
    )
    if(MYSQL_INCLUDE_DIR AND MYSQL_LIB)
        set(MYSQL_INCLUDE_DIRS ${MYSQL_INCLUDE_DIR})
        set(MYSQL_LIBRARIES ${MYSQL_LIB})
    endif()
else()
    set(MYSQL_INCLUDE_DIRS ${MYSQLCPPCONN_INCLUDE_DIRS})
    set(MYSQL_LIBRARIES ${MYSQLCPPCONN_LIBRARIES})
endif()

# 包含目录
include_directories(
    ${CMAKE_SOURCE_DIR}/src
    ${LIBEVENT_INCLUDE_DIRS}
    ${NLOHMANN_JSON_INCLUDE_DIRS}
    ${SPDLOG_INCLUDE_DIRS}
    ${HIREDIS_INCLUDE_DIRS}
    ${MYSQL_INCLUDE_DIRS}
    ${FMT_INCLUDE_DIRS}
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
    ${HIREDIS_LIBRARIES}
    ${MYSQL_LIBRARIES}
    ${SPDLOG_LIBRARIES}
    ${FMT_LIBRARIES}
    crypt
    Threads::Threads
    uuid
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
    ${HIREDIS_LIBRARIES}
    ${MYSQL_LIBRARIES}
    Threads::Threads
)

# 安装规则
install(TARGETS gate_server login_server match_server logic_server data_server
    DESTINATION bin
)

install(DIRECTORY config/ DESTINATION etc/game_server)