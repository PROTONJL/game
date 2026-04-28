-- FPS游戏数据库初始化脚本

-- 创建数据库
CREATE DATABASE IF NOT EXISTS fps_game CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci;

USE fps_game;

-- 用户表
CREATE TABLE IF NOT EXISTS users (
    uid BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    username VARCHAR(50) NOT NULL UNIQUE,
    password_hash VARCHAR(255) NOT NULL,
    email VARCHAR(100),
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,
    last_login TIMESTAMP NULL,
    status TINYINT DEFAULT 1 COMMENT '1: active, 0: banned',
    INDEX idx_username (username),
    INDEX idx_email (email)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- 用户资料表
CREATE TABLE IF NOT EXISTS user_profiles (
    uid BIGINT UNSIGNED PRIMARY KEY,
    nickname VARCHAR(50) NOT NULL,
    level INT DEFAULT 1,
    exp INT DEFAULT 0,
    wins INT DEFAULT 0,
    losses INT DEFAULT 0,
    kills INT DEFAULT 0,
    deaths INT DEFAULT 0,
    rank_score INT DEFAULT 1000,
    avatar_url VARCHAR(255),
    FOREIGN KEY (uid) REFERENCES users(uid) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- 战斗记录表
CREATE TABLE IF NOT EXISTS battle_records (
    battle_id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    room_id VARCHAR(64) NOT NULL,
    player1_uid BIGINT UNSIGNED NOT NULL,
    player2_uid BIGINT UNSIGNED NOT NULL,
    winner_uid BIGINT UNSIGNED,
    player1_kills INT DEFAULT 0,
    player2_kills INT DEFAULT 0,
    player1_deaths INT DEFAULT 0,
    player2_deaths INT DEFAULT 0,
    start_time TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    end_time TIMESTAMP NULL,
    duration_seconds INT,
    FOREIGN KEY (player1_uid) REFERENCES users(uid),
    FOREIGN KEY (player2_uid) REFERENCES users(uid),
    INDEX idx_room_id (room_id),
    INDEX idx_start_time (start_time)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- Token表（用于登录验证）
CREATE TABLE IF NOT EXISTS user_tokens (
    id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    uid BIGINT UNSIGNED NOT NULL,
    token VARCHAR(255) NOT NULL UNIQUE,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    expires_at TIMESTAMP NOT NULL,
    is_valid BOOLEAN DEFAULT TRUE,
    FOREIGN KEY (uid) REFERENCES users(uid) ON DELETE CASCADE,
    INDEX idx_token (token),
    INDEX idx_expires_at (expires_at)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- 匹配队列表
CREATE TABLE IF NOT EXISTS match_queue (
    id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,
    uid BIGINT UNSIGNED NOT NULL UNIQUE,
    rank_score INT DEFAULT 1000,
    joined_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    status TINYINT DEFAULT 1 COMMENT '1: waiting, 0: cancelled',
    FOREIGN KEY (uid) REFERENCES users(uid),
    INDEX idx_rank_score (rank_score),
    INDEX idx_joined_at (joined_at)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- 房间表
CREATE TABLE IF NOT EXISTS rooms (
    room_id VARCHAR(64) PRIMARY KEY,
    player1_uid BIGINT UNSIGNED NOT NULL,
    player2_uid BIGINT UNSIGNED,
    logic_server_host VARCHAR(50),
    logic_server_port INT,
    status TINYINT DEFAULT 1 COMMENT '1: waiting, 2: playing, 3: finished',
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    started_at TIMESTAMP NULL,
    ended_at TIMESTAMP NULL,
    FOREIGN KEY (player1_uid) REFERENCES users(uid),
    FOREIGN KEY (player2_uid) REFERENCES users(uid),
    INDEX idx_status (status),
    INDEX idx_created_at (created_at)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- 插入测试数据（可选）
-- INSERT INTO users (username, password_hash, email) VALUES 
-- ('test_user', '$2b$10$example_hash', 'test@example.com');
