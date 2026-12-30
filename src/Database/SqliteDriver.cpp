// ============================================================
//  nova::SqliteDriver — implementation (sqlite3 amalgamation ke upar)
//
//  sqlite3.h sirf isi file me aata hai. User ke public headers me
//  sqlite ka koi zikr nahi (Driver interface ke peeche chhupa hai).
// ============================================================

#include <nova/Database/DbError.hpp>
#include <nova/Database/Driver.hpp>
#include <nova/Database/SqliteDriver.hpp>
#include <nova/Database/MySqlDriver.hpp>
#include <nova/Database/PostgresDriver.hpp>

#include <sqlite3.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace nova {

namespace {

// Value ko sqlite3_stmt ke ek ? par bandho (index 1-based)
void bindValue(sqlite3_stmt* stmt, std::size_t index, const Value& value)
{
    int rc = SQLITE_OK;
    int pos = static_cast<int>(index);

    switch (value.type()) {
    case Value::Type::Null:
        rc = sqlite3_bind_null(stmt, pos);
        break;
    case Value::Type::Int:
        rc = sqlite3_bind_int64(stmt, pos, static_cast<sqlite3_int64>(value.toInt()));
        break;
    case Value::Type::Double:
        rc = sqlite3_bind_double(stmt, pos, value.toDouble());
        break;
    case Value::Type::Text: {
        const std::string text = value.toText();
        rc = sqlite3_bind_text(stmt, pos, text.c_str(), static_cast<int>(text.size()), SQLITE_TRANSIENT);
        break;
    }
    case Value::Type::Blob: {
        const std::vector<unsigned char>& blob = value.toBlob();
        rc = sqlite3_bind_blob(stmt, pos, blob.data(), static_cast<int>(blob.size()), SQLITE_TRANSIENT);
        break;
    }
    }

    if (rc != SQLITE_OK) throw DbError("bind failed", rc, "");
}

// sqlite3_stmt ka ek column -> nova::Value
Value columnValue(sqlite3_stmt* stmt, int column)
{
    switch (sqlite3_column_type(stmt, column)) {
    case SQLITE_INTEGER:
        return Value(static_cast<long long>(sqlite3_column_int64(stmt, column)));
    case SQLITE_FLOAT:
        return Value(sqlite3_column_double(stmt, column));
    case SQLITE_TEXT: {
        const unsigned char* text = sqlite3_column_text(stmt, column);
        int bytes = sqlite3_column_bytes(stmt, column);
        if (text == nullptr) return Value(nullptr);
        return Value(std::string(reinterpret_cast<const char*>(text), static_cast<std::size_t>(bytes)));
    }
    case SQLITE_BLOB: {
        const void* blob = sqlite3_column_blob(stmt, column);
        int bytes = sqlite3_column_bytes(stmt, column);
        std::vector<unsigned char> out;
        if (blob != nullptr && bytes > 0) {
            const unsigned char* begin = static_cast<const unsigned char*>(blob);
            out.assign(begin, begin + bytes);
        }
        return Value(std::move(out));
    }
    default:
        return Value(nullptr);
    }
}

// ============================================================
//  SqliteStatement — Statement interface ka SQLite wala hissa
// ============================================================
class SqliteStatement : public Statement {
public:
    SqliteStatement(sqlite3* db, const std::string& sql) : db_(db), sql_(sql)
    {
        int rc = sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt_, nullptr);
        if (rc != SQLITE_OK) {
            std::string message = sqlite3_errmsg(db_);
            throw DbError(message, rc, sql);
        }
    }

    ~SqliteStatement() override
    {
        if (stmt_ != nullptr) sqlite3_finalize(stmt_);
    }

    void bind(std::size_t index, const Value& value) override
    {
        std::size_t total = parameterCount();
        if (index < 1 || index > total)
            throw DbError("bind index out of range: " + std::to_string(index) +
                          " (statement has " + std::to_string(total) + " parameter(s))");
        bindValue(stmt_, index, value);
    }

    bool step() override
    {
        row_.clear();
        if (stmt_ == nullptr) return false;

        int rc = sqlite3_step(stmt_);
        if (rc == SQLITE_ROW) {
            int columns = sqlite3_column_count(stmt_);
            row_.reserve(static_cast<std::size_t>(columns));
            for (int i = 0; i < columns; ++i) row_.push_back(columnValue(stmt_, i));
            return true;
        }
        if (rc == SQLITE_DONE) return false;
        throw DbError(sqlite3_errmsg(db_), rc, sql_);
    }

    const std::vector<Value>& row() const override { return row_; }

    std::vector<std::string> columns() const override
    {
        std::vector<std::string> names;
        if (stmt_ == nullptr) return names;
        int columns = sqlite3_column_count(stmt_);
        names.reserve(static_cast<std::size_t>(columns));
        for (int i = 0; i < columns; ++i) {
            const char* name = sqlite3_column_name(stmt_, i);
            names.emplace_back(name == nullptr ? "" : name);
        }
        return names;
    }

    void reset() override
    {
        row_.clear();
        if (stmt_ == nullptr) return;
        sqlite3_reset(stmt_);
        sqlite3_clear_bindings(stmt_);
    }

    std::size_t parameterCount() const override
    {
        if (stmt_ == nullptr) return 0;
        return static_cast<std::size_t>(sqlite3_bind_parameter_count(stmt_));
    }

    long long changes() const override { return static_cast<long long>(sqlite3_changes(db_)); }

private:
    sqlite3* db_;
    std::string sql_;
    sqlite3_stmt* stmt_ = nullptr;
    std::vector<Value> row_;
};

} // namespace

// ---- SqliteDriver ----

SqliteDriver::SqliteDriver() = default;

SqliteDriver::~SqliteDriver()
{
    close();
}

void SqliteDriver::open(const std::string& path)
{
    if (db_ != nullptr) throw DbError("connection already open");
    if (path.empty()) throw DbError("database path is empty (use \":memory:\" for a RAM database)");

    int rc = sqlite3_open_v2(path.c_str(), &db_, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
    if (rc != SQLITE_OK) {
        std::string message = db_ != nullptr ? sqlite3_errmsg(db_) : "cannot open database";
        if (db_ != nullptr) {
            sqlite3_close(db_);
            db_ = nullptr;
        }
        throw DbError("open failed: " + message, rc, path);
    }
}

void SqliteDriver::close()
{
    if (db_ == nullptr) return;
    // close_v2: agar koi statement abhi zinda hai to close defer ho jaata hai
    // (handle chalta rehta hai). sqlite3_close() SQLITE_BUSY deta aur handle
    // khula chhod deta tha -> leak + isOpen() jhooth bolta tha.
    sqlite3_close_v2(db_);
    db_ = nullptr;
}

bool SqliteDriver::isOpen() const { return db_ != nullptr; }

void SqliteDriver::requireOpen() const
{
    if (db_ == nullptr) throw DbError("connection is not open (call open() first)");
}

void SqliteDriver::exec(const std::string& sql)
{
    requireOpen();

    char* message = nullptr;
    int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &message);
    if (rc != SQLITE_OK) {
        std::string text = message != nullptr ? message : sqlite3_errmsg(db_);
        if (message != nullptr) sqlite3_free(message);
        throw DbError(text, rc, sql);
    }
    if (message != nullptr) sqlite3_free(message);
}

ResultSet SqliteDriver::query(const std::string& sql, const std::vector<Value>& params)
{
    requireOpen();

    SqliteStatement statement(db_, sql);
    for (std::size_t i = 0; i < params.size(); ++i) statement.bind(i + 1, params[i]);

    std::vector<std::string> columns = statement.columns();
    std::vector<std::vector<Value>> rows;
    while (statement.step()) rows.push_back(statement.row());

    return ResultSet(std::move(columns), std::move(rows));
}

std::unique_ptr<Statement> SqliteDriver::prepare(const std::string& sql)
{
    requireOpen();
    return std::unique_ptr<Statement>(new SqliteStatement(db_, sql));
}

long long SqliteDriver::lastInsertId() const
{
    requireOpen();
    return static_cast<long long>(sqlite3_last_insert_rowid(db_));
}

long long SqliteDriver::changes() const
{
    requireOpen();
    return static_cast<long long>(sqlite3_changes(db_));
}

void SqliteDriver::begin() { exec("BEGIN"); }

void SqliteDriver::commit() { exec("COMMIT"); }

void SqliteDriver::rollback() { exec("ROLLBACK"); }

void SqliteDriver::savepoint(const std::string& name) { exec("SAVEPOINT " + validateSavepointName(name)); }

void SqliteDriver::releaseSavepoint(const std::string& name) { exec("RELEASE SAVEPOINT " + validateSavepointName(name)); }

void SqliteDriver::rollbackTo(const std::string& name) { exec("ROLLBACK TO SAVEPOINT " + validateSavepointName(name)); }

// ---- DriverFactory ----

std::unique_ptr<Driver> DriverFactory::create(const std::string& name)
{
    if (name == "sqlite" || name == "sqlite3") return std::unique_ptr<Driver>(new SqliteDriver());
    if (name == "postgres" || name == "postgresql" || name == "pg")
        return std::unique_ptr<Driver>(new PostgresDriver());
    if (name == "mysql" || name == "mariadb") return std::unique_ptr<Driver>(new MySqlDriver());
    throw DbError("database driver '" + name +
                  "' is not available (available: sqlite, postgres, mysql)");
}

std::vector<std::string> DriverFactory::available() { return {"sqlite", "postgres", "mysql"}; }

bool DriverFactory::supports(const std::string& name)
{
    return name == "sqlite" || name == "sqlite3" || name == "postgres" ||
           name == "postgresql" || name == "pg" || name == "mysql" || name == "mariadb";
}

} // namespace nova
