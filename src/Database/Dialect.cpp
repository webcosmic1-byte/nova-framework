// ============================================================
//  Dialect.cpp — SQLite / PostgreSQL / MySQL SQL banane ka niyam
// ============================================================

#include <nova/Database/Dialect.hpp>

#include <nova/Database/Connection.hpp>
#include <nova/Database/ResultSet.hpp>

#include <cctype>

namespace nova {

namespace {

std::string lower(std::string s)
{
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

} // namespace

Dialect Dialect::forDriver(const std::string& driverName)
{
    const std::string n = lower(driverName);
    if (n.empty() || n == "sqlite" || n == "sqlite3") {
        return Dialect(Kind::Sqlite);
    }
    if (n == "postgres" || n == "postgresql" || n == "pg") {
        return Dialect(Kind::Postgres);
    }
    if (n == "mysql" || n == "mariadb") {
        return Dialect(Kind::MySql);
    }
    throw DbError("unknown driver/dialect: '" + driverName
                  + "' (sqlite / postgres / mysql me se ek chuno)");
}

std::string Dialect::name() const
{
    switch (kind_) {
    case Kind::Sqlite:
        return "sqlite";
    case Kind::Postgres:
        return "postgres";
    case Kind::MySql:
        return "mysql";
    }
    return "sqlite";
}

// ------------------------------------------------------------
//  Types
// ------------------------------------------------------------
std::string Dialect::typeName(ColumnType type, int length, int precision, int scale) const
{
    const std::string strLen = "VARCHAR(" + std::to_string(length) + ")";
    const std::string dec = std::to_string(precision) + ", " + std::to_string(scale);

    if (kind_ == Kind::Sqlite) {
        // SQLite ka behaviour pehle jaisa hi rakha gaya hai (dynamic typing,
        // type names sirf documentation hain).
        switch (type) {
        case ColumnType::Integer:    return "INTEGER";
        case ColumnType::BigInteger: return "BIGINT";
        case ColumnType::String:     return strLen;
        case ColumnType::Text:       return "TEXT";
        case ColumnType::Boolean:    return "BOOLEAN";
        case ColumnType::Float:      return "FLOAT";
        case ColumnType::Double:     return "DOUBLE";
        case ColumnType::Decimal:    return "DECIMAL(" + dec + ")";
        case ColumnType::Timestamp:  return "TIMESTAMP";
        case ColumnType::DateTime:   return "DATETIME";
        case ColumnType::Json:       return "JSON";
        case ColumnType::Blob:       return "BLOB";
        }
        return "TEXT";
    }

    if (kind_ == Kind::Postgres) {
        switch (type) {
        case ColumnType::Integer:    return "INTEGER";
        case ColumnType::BigInteger: return "BIGINT";
        case ColumnType::String:     return strLen;
        case ColumnType::Text:       return "TEXT";
        case ColumnType::Boolean:    return "BOOLEAN";
        case ColumnType::Float:      return "REAL";
        case ColumnType::Double:     return "DOUBLE PRECISION";
        case ColumnType::Decimal:    return "NUMERIC(" + dec + ")";
        case ColumnType::Timestamp:  return "TIMESTAMP";
        case ColumnType::DateTime:   return "TIMESTAMP";
        case ColumnType::Json:       return "JSONB";
        case ColumnType::Blob:       return "BYTEA";
        }
        return "TEXT";
    }

    // MySQL
    switch (type) {
    case ColumnType::Integer:    return "INT";
    case ColumnType::BigInteger: return "BIGINT";
    case ColumnType::String:     return strLen;
    case ColumnType::Text:       return "TEXT";
    case ColumnType::Boolean:    return "TINYINT(1)";
    case ColumnType::Float:      return "FLOAT";
    case ColumnType::Double:     return "DOUBLE";
    case ColumnType::Decimal:    return "DECIMAL(" + dec + ")";
    case ColumnType::Timestamp:  return "DATETIME";
    case ColumnType::DateTime:   return "DATETIME";
    case ColumnType::Json:       return "JSON";
    case ColumnType::Blob:       return "LONGBLOB";
    }
    return "TEXT";
}

std::string Dialect::autoIncrementType() const
{
    switch (kind_) {
    case Kind::Sqlite:   return "INTEGER";
    case Kind::Postgres: return "BIGSERIAL";
    case Kind::MySql:    return "BIGINT";
    }
    return "INTEGER";
}

std::string Dialect::autoIncrementColumn(const std::string& column) const
{
    const std::string q = quoteIdentifier(column);
    switch (kind_) {
    case Kind::Sqlite:
        return q + " INTEGER PRIMARY KEY AUTOINCREMENT";
    case Kind::Postgres:
        return q + " BIGSERIAL PRIMARY KEY";
    case Kind::MySql:
        return q + " BIGINT NOT NULL AUTO_INCREMENT PRIMARY KEY";
    }
    return q + " INTEGER PRIMARY KEY AUTOINCREMENT";
}

// ------------------------------------------------------------
//  Misc
// ------------------------------------------------------------
std::string Dialect::currentTimestamp() const
{
    switch (kind_) {
    case Kind::Sqlite:   return "datetime('now')";
    case Kind::Postgres: return "CURRENT_TIMESTAMP";
    case Kind::MySql:    return "NOW()";
    }
    return "datetime('now')";
}

std::string Dialect::quoteIdentifier(const std::string& name) const
{
    const char q = (kind_ == Kind::MySql) ? '`' : '"';
    std::string out(1, q);
    for (char c : name) {
        if (c == q) {
            out += q;
            out += q;
        } else {
            out += c;
        }
    }
    out += q;
    return out;
}

// ------------------------------------------------------------
//  Catalog queries
// ------------------------------------------------------------
std::string Dialect::hasTableSql() const
{
    switch (kind_) {
    case Kind::Sqlite:
        return "SELECT name FROM sqlite_master WHERE type = 'table' AND name = ?";
    case Kind::Postgres:
        return "SELECT table_name FROM information_schema.tables "
               "WHERE table_schema = current_schema() AND table_name = ?";
    case Kind::MySql:
        return "SELECT table_name FROM information_schema.tables "
               "WHERE table_schema = DATABASE() AND table_name = ?";
    }
    return "";
}

std::string Dialect::hasColumnSql() const
{
    switch (kind_) {
    case Kind::Sqlite:
        return "SELECT name FROM pragma_table_info(?) WHERE name = ?";
    case Kind::Postgres:
        return "SELECT column_name FROM information_schema.columns "
               "WHERE table_schema = current_schema() AND table_name = ? AND column_name = ?";
    case Kind::MySql:
        return "SELECT column_name FROM information_schema.columns "
               "WHERE table_schema = DATABASE() AND table_name = ? AND column_name = ?";
    }
    return "";
}

std::string Dialect::tableListSql() const
{
    switch (kind_) {
    case Kind::Sqlite:
        return "SELECT name FROM sqlite_master WHERE type = 'table' "
               "AND name NOT LIKE 'sqlite_%' ORDER BY name";
    case Kind::Postgres:
        return "SELECT table_name AS name FROM information_schema.tables "
               "WHERE table_schema = current_schema() AND table_type = 'BASE TABLE' ORDER BY table_name";
    case Kind::MySql:
        return "SELECT table_name AS name FROM information_schema.tables "
               "WHERE table_schema = DATABASE() AND table_type = 'BASE TABLE' ORDER BY table_name";
    }
    return "";
}

std::string Dialect::columnListSql() const
{
    switch (kind_) {
    case Kind::Sqlite:
        return "SELECT name FROM pragma_table_info(?)";
    case Kind::Postgres:
        return "SELECT column_name AS name FROM information_schema.columns "
               "WHERE table_schema = current_schema() AND table_name = ? ORDER BY ordinal_position";
    case Kind::MySql:
        return "SELECT column_name AS name FROM information_schema.columns "
               "WHERE table_schema = DATABASE() AND table_name = ? ORDER BY ordinal_position";
    }
    return "";
}

// ------------------------------------------------------------
//  Catalog helpers
// ------------------------------------------------------------
bool Dialect::hasTable(Connection& conn, const std::string& table) const
{
    ResultSet rs = conn.query(hasTableSql(), {table});
    return !rs.empty();
}

bool Dialect::hasColumn(Connection& conn, const std::string& table, const std::string& column) const
{
    ResultSet rs = conn.query(hasColumnSql(), {table, column});
    return !rs.empty();
}

std::vector<std::string> Dialect::tables(Connection& conn) const
{
    ResultSet rs = conn.query(tableListSql());
    std::vector<std::string> out;
    for (std::size_t i = 0; i < rs.rowCount(); ++i) {
        out.push_back(rs.row(i).getString("name"));
    }
    return out;
}

std::vector<std::string> Dialect::columns(Connection& conn, const std::string& table) const
{
    ResultSet rs = conn.query(columnListSql(), {table});
    std::vector<std::string> out;
    for (std::size_t i = 0; i < rs.rowCount(); ++i) {
        out.push_back(rs.row(i).getString("name"));
    }
    return out;
}

} // namespace nova
