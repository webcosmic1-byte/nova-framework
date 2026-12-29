#pragma once

// ============================================================
//  nova::MySqlDriver — MySQL driver, seedha client/server protocol par
//
//  Koi libmysqlclient nahi — TCP socket + MySQL protocol (text protocol).
//  DSN: mysql://user:password@host:port/dbname  (port 3306)
//
//  Auth: mysql_native_password (SHA1) aur caching_sha2_password ka fast path
//  (SHA256). caching_sha2 ka "full authentication" (TLS ke bina RSA) support
//  NAHI hai — server agar us par bheje to DbError aata hai.
//
//  Text protocol me bind params nahi hote, isliye `?` ki jagah value ko
//  properly escaped literal banake SQL me daala jaata hai
//  (nova::mysql::bindParams — unit-tested).
//
//      nova::Connection db;
//      db.openDriver("mysql", "mysql://nova:secret@127.0.0.1:3306/app");
//      db.exec("CREATE TABLE t (id INT AUTO_INCREMENT PRIMARY KEY, name VARCHAR(50))");
//      db.query("INSERT INTO t (name) VALUES (?)", {"Ram"});
//      db.lastInsertId();     // OK packet se
// ============================================================

#include <nova/Database/Driver.hpp>
#include <nova/Database/Dsn.hpp>
#include <nova/Database/MySqlProtocol.hpp>
#include <nova/Database/SocketStream.hpp>

#include <memory>
#include <string>
#include <vector>

namespace nova {

class MySqlDriver : public Driver {
public:
    MySqlDriver() = default;
    ~MySqlDriver() override;

    const char* name() const override { return "mysql"; }

    void open(const std::string& dsn) override;
    void close() override;
    bool isOpen() const override { return sock_.isOpen() && ready_; }

    void exec(const std::string& sql) override;
    ResultSet query(const std::string& sql, const std::vector<Value>& params) override;
    std::unique_ptr<Statement> prepare(const std::string& sql) override;

    long long lastInsertId() const override { return lastInsertId_; }
    long long changes() const override { return changes_; }

    void begin() override;
    void commit() override;
    void rollback() override;
    void savepoint(const std::string& name) override;
    void releaseSavepoint(const std::string& name) override;
    void rollbackTo(const std::string& name) override;

    // ---- andar ka kaam (MySqlStatement bhi use karta hai) ----
    ResultSet runQuery(const std::string& sql);

private:
    void writePacket(const std::string& payload);
    std::string readPacket();
    void handshake(const Dsn& dsn);

    SocketStream sock_;
    bool ready_ = false;
    unsigned char sequence_ = 0;
    long long changes_ = 0;
    long long lastInsertId_ = 0;
};

} // namespace nova
