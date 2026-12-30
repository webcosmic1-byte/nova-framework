#pragma once

#include <cctype>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <nova/Database/DbError.hpp>
#include <nova/Database/ResultSet.hpp>
#include <nova/Database/Value.hpp>

namespace nova {

// ============================================================
//  validateSavepointName — savepoint naam ka identifier check
//
//  Connection aur teeno driver isi ko use karte hain, taaki
//  driver->savepoint("x; DROP TABLE t") bhi DbError de.
// ============================================================
inline std::string validateSavepointName(const std::string& name)
{
    bool ok = !name.empty() && name.size() <= 64;
    for (std::size_t i = 0; ok && i < name.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(name[i]);
        const bool letter = std::isalpha(ch) != 0 || ch == '_';
        const bool digit = std::isdigit(ch) != 0;
        ok = (i == 0) ? letter : (letter || digit);
    }
    if (!ok) throw DbError("savepoint name is not a valid identifier: '" + name + "'");
    return name;
}

// ============================================================
//  nova::Statement — ek prepared statement ka driver-side handle
//
//  Connection/PreparedStatement isi ko use karte hain, isliye naya driver
//  (Postgres/MySQL) sirf ye 6 method bharega.
//
//  Index 1 se shuru hota hai (jaise SQL ke ? — 1st, 2nd, 3rd).
// ============================================================
class Statement {
public:
    virtual ~Statement() = default;

    // ? ko value se bandho (index 1-based). Galat index -> DbError.
    virtual void bind(std::size_t index, const Value& value) = 0;

    // Ek row aage badho. true = row mili, false = statement khatam.
    virtual bool step() = 0;

    // step() ke baad current row ki values (column order me)
    virtual const std::vector<Value>& row() const = 0;

    // Statement ke columns ke naam
    virtual std::vector<std::string> columns() const = 0;

    // Shuru se dobara — bindings saaf
    virtual void reset() = 0;

    // Kitne ? hain
    virtual std::size_t parameterCount() const = 0;

    // Last DML ne kitni rows badli
    virtual long long changes() const = 0;
};

// ============================================================
//  nova::Driver — database driver ka interface
//
//  Teen driver hain: nova::SqliteDriver ("sqlite"), nova::PostgresDriver
//  ("postgres") aur nova::MySqlDriver ("mysql"). Connection ka baaki code
//  (logging, transactions, prepared statements) sab ke saath waise hi chalta hai.
//
//  Driver khud logging nahi karta; wo Connection karta hai.
// ============================================================
class Driver {
public:
    virtual ~Driver() = default;

    // "sqlite"
    virtual const char* name() const = 0;

    // dsn: SQLite ke liye file path ya ":memory:"
    virtual void open(const std::string& dsn) = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;

    // Bina result wali SQL (CREATE/INSERT/UPDATE/DELETE/PRAGMA...)
    virtual void exec(const std::string& sql) = 0;

    // Result wali SQL, ? bind params ke saath
    virtual ResultSet query(const std::string& sql, const std::vector<Value>& params) = 0;

    // Prepared statement (bina bind ke)
    virtual std::unique_ptr<Statement> prepare(const std::string& sql) = 0;

    virtual long long lastInsertId() const = 0;
    virtual long long changes() const = 0;

    virtual void begin() = 0;
    virtual void commit() = 0;
    virtual void rollback() = 0;
    virtual void savepoint(const std::string& name) = 0;
    virtual void releaseSavepoint(const std::string& name) = 0;
    virtual void rollbackTo(const std::string& name) = 0;

    // Statement isi token ko weak_ptr me rakhta hai: driver destroy hone ke
    // baad statement dangling reference par call karne ke bajaye DbError deta hai.
    std::weak_ptr<int> lifetimeToken() const { return lifetime_; }

protected:
    std::shared_ptr<int> lifetime_ = std::make_shared<int>(0);
};

// ============================================================
//  nova::DriverFactory — naam se driver banao
//
//      DriverFactory::create("sqlite");   // -> SqliteDriver
//      DriverFactory::available();        // {"sqlite", "postgres", "mysql"}
//      DriverFactory::create("postgres"); // -> PostgresDriver
//      DriverFactory::create("mysql");    // -> MySqlDriver
//      DriverFactory::create("oracle");   // -> DbError ("... nahi hai")
//
//  "sqlite", "postgres" (alias "postgresql"/"pg") aur "mysql" available hain.
// ============================================================
class DriverFactory {
public:
    static std::unique_ptr<Driver> create(const std::string& name);
    static std::vector<std::string> available();
    static bool supports(const std::string& name);
};

} // namespace nova
