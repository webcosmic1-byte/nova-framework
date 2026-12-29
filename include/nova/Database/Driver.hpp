#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <nova/Database/ResultSet.hpp>
#include <nova/Database/Value.hpp>

namespace nova {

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
