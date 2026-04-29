#pragma once

#include <memory>
#include <mysql_connection.h>
#include <cppconn/prepared_statement.h>
#include <cppconn/resultset.h>
#include <cppconn/statement.h>

namespace common {
namespace db {

// RAII wrapper for ResultSet
class ResultSetPtr {
public:
    explicit ResultSetPtr(sql::ResultSet* ptr = nullptr) : ptr_(ptr) {}
    
    ~ResultSetPtr() {
        if (ptr_) {
            delete ptr_;
        }
    }
    
    // 禁止拷贝
    ResultSetPtr(const ResultSetPtr&) = delete;
    ResultSetPtr& operator=(const ResultSetPtr&) = delete;
    
    // 允许移动
    ResultSetPtr(ResultSetPtr&& other) noexcept : ptr_(other.ptr_) {
        other.ptr_ = nullptr;
    }
    
    ResultSetPtr& operator=(ResultSetPtr&& other) noexcept {
        if (this != &other) {
            if (ptr_) {
                delete ptr_;
            }
            ptr_ = other.ptr_;
            other.ptr_ = nullptr;
        }
        return *this;
    }
    
    sql::ResultSet* get() const { return ptr_; }
    sql::ResultSet* operator->() const { return ptr_; }
    explicit operator bool() const { return ptr_ != nullptr; }
    
private:
    sql::ResultSet* ptr_;
};

// RAII wrapper for PreparedStatement
class PreparedStatementPtr {
public:
    explicit PreparedStatementPtr(sql::PreparedStatement* ptr = nullptr) : ptr_(ptr) {}
    
    ~PreparedStatementPtr() {
        if (ptr_) {
            delete ptr_;
        }
    }
    
    // 禁止拷贝
    PreparedStatementPtr(const PreparedStatementPtr&) = delete;
    PreparedStatementPtr& operator=(const PreparedStatementPtr&) = delete;
    
    // 允许移动
    PreparedStatementPtr(PreparedStatementPtr&& other) noexcept : ptr_(other.ptr_) {
        other.ptr_ = nullptr;
    }
    
    PreparedStatementPtr& operator=(PreparedStatementPtr&& other) noexcept {
        if (this != &other) {
            if (ptr_) {
                delete ptr_;
            }
            ptr_ = other.ptr_;
            other.ptr_ = nullptr;
        }
        return *this;
    }
    
    sql::PreparedStatement* get() const { return ptr_; }
    sql::PreparedStatement* operator->() const { return ptr_; }
    explicit operator bool() const { return ptr_ != nullptr; }
    
private:
    sql::PreparedStatement* ptr_;
};

// RAII wrapper for Statement
class StatementPtr {
public:
    explicit StatementPtr(sql::Statement* ptr = nullptr) : ptr_(ptr) {}
    
    ~StatementPtr() {
        if (ptr_) {
            delete ptr_;
        }
    }
    
    // 禁止拷贝
    StatementPtr(const StatementPtr&) = delete;
    StatementPtr& operator=(const StatementPtr&) = delete;
    
    // 允许移动
    StatementPtr(StatementPtr&& other) noexcept : ptr_(other.ptr_) {
        other.ptr_ = nullptr;
    }
    
    StatementPtr& operator=(StatementPtr&& other) noexcept {
        if (this != &other) {
            if (ptr_) {
                delete ptr_;
            }
            ptr_ = other.ptr_;
            other.ptr_ = nullptr;
        }
        return *this;
    }
    
    sql::Statement* get() const { return ptr_; }
    sql::Statement* operator->() const { return ptr_; }
    explicit operator bool() const { return ptr_ != nullptr; }
    
private:
    sql::Statement* ptr_;
};

} // namespace db
} // namespace common
