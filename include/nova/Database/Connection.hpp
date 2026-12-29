#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <nova/Database/DbError.hpp>
#include <nova/Database/Dialect.hpp>
#include <nova/Database/Driver.hpp>
#include <nova/Database/PreparedStatement.hpp>
#include <nova/Database/QueryBuilder.hpp>
#include <nova/Database/QueryLog.hpp>
#include <nova/Database/ResultSet.hpp>
#include <nova/Database/Value.hpp>

namespace nova {

// ============================================================
//  nova::Connection — ek database connection (SQLite abhi)
//
//      nova::Connection db;
//      db.open(":memory:");                     // ya "app.db"
//      db.exec("CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT)");
//
//      db.query("INSERT INTO users (name) VALUES (?)", {"Ram"});
//      db.lastInsertId();                       // 1
//
//      auto rs = db.query("SELECT id, name FROM users WHERE name = ?", {"Ram"});
//      rs.row(0).getString("name");             // "Ram"
//
//      db.begin();
//      db.exec("UPDATE users SET name = 'Sita'");
//      db.rollback();                           // update wapas udd gaya
//
//      db.setLogging(true);                     // har statement log hota hai
//      db.log();  db.queryCount();  db.totalTimeMs();  db.clearLog();
//
//  Koi bhi SQL error -> nova::DbError (sqlite code ke saath).
//  Connection copy nahi hota (move hota hai).
// ============================================================
class Connection {
public:
    Connection() = default;
    // driver banao, dsn se open karo: Connection::withDriver("sqlite", ":memory:")
    ~Connection();

    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    Connection(Connection&&) noexcept = default;
    Connection& operator=(Connection&&) noexcept = default;

    // ---- kholna / band karna ----
    // Default driver = SQLite. ":memory:" = RAM me temporary DB.
    void open(const std::string& path);
    void openSqlite(const std::string& path) { open(path); }
    // Naam se driver (abhi sirf "sqlite"): Connection::withDriver("sqlite", ":memory:")
    void openDriver(const std::string& driverName, const std::string& dsn);
    // PostgreSQL: postgres://user:password@host:port/dbname
    void openPostgres(const std::string& dsn) { openDriver("postgres", dsn); }
    // MySQL: mysql://user:password@host:port/dbname
    void openMySql(const std::string& dsn) { openDriver("mysql", dsn); }
    void close();
    bool isOpen() const;
    const std::string& driverName() const { return driverName_; }
    // is connection ka SQL dialect — driver ke naam se apne aap
    // ("sqlite" -> sqlite, "postgres"/"postgresql"/"pg" -> postgres, "mysql" -> mysql).
    // Driver abhi khola nahi to SQLite (default) maana jaata hai.
    Dialect dialect() const
    {
        return driverName_.empty() ? Dialect() : Dialect::forDriver(driverName_);
    }
    Driver* driver() const { return driver_.get(); }

    // ---- SQL ----
    void exec(const std::string& sql);
    ResultSet query(const std::string& sql, const std::vector<Value>& params = {});
    PreparedStatement prepare(const std::string& sql);

    long long lastInsertId() const;
    long long changes() const;

    // ---- query builder ----
    // db.table("users").where("age", ">", 18).orderBy("name").get()
    QueryBuilder table(const std::string& name) { return QueryBuilder(*this).table(name); }

    // ---- transactions ----
    void begin();
    void commit();
    void rollback();
    void savepoint(const std::string& name);
    void releaseSavepoint(const std::string& name);
    void rollbackTo(const std::string& name);

    // ---- query log / profiling ----
    void setLogging(bool on);
    bool logging() const;
    const std::vector<QueryLogEntry>& log() const { return log_->entries(); }
    void clearLog();
    std::size_t queryCount() const { return log_->count(); }
    double totalTimeMs() const { return log_->totalTimeMs(); }
    void setLogCallback(QueryLog::Callback callback) { log_->setCallback(std::move(callback)); }

private:
    void requireOpen() const;
    static std::string checkSavepointName(const std::string& name);

    std::unique_ptr<Driver> driver_;
    std::shared_ptr<QueryLog> log_ = std::make_shared<QueryLog>();
    std::string driverName_;
};

} // namespace nova
