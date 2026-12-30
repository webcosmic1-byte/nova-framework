#pragma once

// ============================================================
//  nova::Dialect — ek SQL dialect (SQLite / PostgreSQL / MySQL)
//
//  Schema builder aur Migrator SQLite-only SQL banate the. Ab wo apna
//  SQL isi Dialect se banate hain, aur dialect connection ke driver se
//  apne aap nikal aata hai:
//
//      nova::Connection db;
//      db.open("app.db");                     // sqlite
//      db.dialect().name();                   // "sqlite"
//
//      nova::Dialect d = nova::Dialect::forDriver("postgres");
//      d.typeName(nova::Dialect::ColumnType::Boolean);   // "BOOLEAN"
//      d.quoteIdentifier("na\"me");                       // "\"na\"\"me\""
//
//  User ko kuch badalna nahi padta — driver/DSN chuno, dialect automatic.
// ============================================================

#include <string>
#include <vector>

#include <nova/Database/DbError.hpp>

namespace nova {

class Connection;

class Dialect {
public:
    enum class Kind { Sqlite, Postgres, MySql };

    // Schema ke column kinds
    enum class ColumnType {
        Integer, BigInteger, String, Text, Boolean, Float, Double, Decimal,
        Timestamp, DateTime, Json, Blob
    };

    Dialect() = default;                                  // default: SQLite
    explicit Dialect(Kind kind) : kind_(kind) {}

    // "sqlite" / "postgres" (alias "postgresql", "pg") / "mysql"
    // unknown -> nova::DbError
    static Dialect forDriver(const std::string& driverName);

    Kind kind() const { return kind_; }
    std::string name() const;                             // "sqlite"/"postgres"/"mysql"
    bool isSqlite() const { return kind_ == Kind::Sqlite; }
    bool isPostgres() const { return kind_ == Kind::Postgres; }
    bool isMySql() const { return kind_ == Kind::MySql; }

    // ---- types ----
    std::string typeName(ColumnType type, int length = 255, int precision = 10,
                         int scale = 2) const;
    // autoincrement column ka base type: INTEGER / BIGSERIAL / BIGINT
    std::string autoIncrementType() const;
    // poora autoincrement column: `"id" INTEGER PRIMARY KEY AUTOINCREMENT` jaisa
    std::string autoIncrementColumn(const std::string& column) const;

    // ---- misc SQL ----
    std::string currentTimestamp() const;                 // datetime('now') / CURRENT_TIMESTAMP / NOW()
    std::string quoteIdentifier(const std::string& name) const;   // "x" / `x`

    // ---- catalog queries (? = bind placeholder) ----
    std::string hasTableSql() const;      // ? = table name
    std::string hasColumnSql() const;     // ? = table, ? = column
    std::string tableListSql() const;     // sab tables, ORDER BY name
    std::string columnListSql() const;    // ? = table -> column "name"

    // ---- capability flags ----
    bool supportsIndexIfNotExists() const { return kind_ != Kind::MySql; }
    bool supportsRenameColumn() const { return true; }
    bool supportsDropColumn() const { return true; }
    bool supportsAddColumn() const { return true; }
    // MySQL bhi ALTER TABLE ... ADD COLUMN id BIGINT AUTO_INCREMENT PRIMARY KEY
    // allow karta hai; sirf SQLite me naya AUTOINCREMENT column nahi jud sakta.
    bool supportsAddAutoIncrement() const { return kind_ != Kind::Sqlite; }

    // ---- catalog helpers (connection par chalate hain) ----
    bool hasTable(Connection& conn, const std::string& table) const;
    bool hasColumn(Connection& conn, const std::string& table, const std::string& column) const;
    std::vector<std::string> tables(Connection& conn) const;
    std::vector<std::string> columns(Connection& conn, const std::string& table) const;

private:
    Kind kind_ = Kind::Sqlite;
};

} // namespace nova
