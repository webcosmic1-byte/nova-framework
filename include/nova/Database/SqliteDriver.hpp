#pragma once

#include <memory>
#include <string>
#include <vector>

#include <nova/Database/Driver.hpp>
#include <nova/Database/ResultSet.hpp>
#include <nova/Database/Value.hpp>

// sqlite3.h public header me nahi aata (wo Nova ke andar hi use hota hai).
// Isliye aage ka declaration kaafi hai.
struct sqlite3;

namespace nova {

// ============================================================
//  nova::SqliteDriver — SQLite driver (database core ka pehla driver)
//
//      nova::SqliteDriver db;
//      db.open(":memory:");              // ya "/path/to/app.db"
//      db.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");
//      auto rs = db.query("SELECT name FROM t WHERE id = ?", {1});
//      db.lastInsertId();                // last INSERT ka rowid
//      db.changes();                     // last DML ne kitni rows badli
//      db.close();
//
//  SQLite ka include path private hai: user ko sqlite3.h include nahi
//  karna padta, sirf <nova/Database.hpp>.
//
//  SQLite public domain hai; amalgamation build ke waqt fetch hota hai.
// ============================================================
class SqliteDriver : public Driver {
public:
    SqliteDriver();
    ~SqliteDriver() override;

    SqliteDriver(const SqliteDriver&) = delete;
    SqliteDriver& operator=(const SqliteDriver&) = delete;

    const char* name() const override { return "sqlite"; }

    // path: ":memory:" ya file ka path. Pehle se open ho to DbError.
    void open(const std::string& path) override;
    void close() override;
    bool isOpen() const override;

    void exec(const std::string& sql) override;
    ResultSet query(const std::string& sql, const std::vector<Value>& params = {}) override;
    std::unique_ptr<Statement> prepare(const std::string& sql) override;

    long long lastInsertId() const override;
    long long changes() const override;

    void begin() override;
    void commit() override;
    void rollback() override;
    void savepoint(const std::string& name) override;
    void releaseSavepoint(const std::string& name) override;
    void rollbackTo(const std::string& name) override;

    // Andar ka sqlite3* (Nova ke andar ke code ke liye; khaali ho sakta hai)
    sqlite3* handle() const { return db_; }

private:
    void requireOpen() const;
    sqlite3* db_ = nullptr;
};

} // namespace nova
