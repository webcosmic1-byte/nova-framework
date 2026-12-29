// ============================================================
//  nova::Connection — implementation
//
//  Connection driver ko wrap karta hai aur har statement ko QueryLog
//  me likhta hai (sql, params, milliseconds, rows, ok/error).
// ============================================================

#include <nova/Database/Connection.hpp>

#include <cctype>
#include <chrono>

namespace nova {

namespace {

double elapsedMs(std::chrono::steady_clock::time_point start)
{
    auto now = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::milli>(now - start).count();
}

// Chhote transaction statements (BEGIN/COMMIT/SAVEPOINT...) ko log karte hue chalao
template <typename Fn>
void runLogged(QueryLog& log, const std::string& sql, Fn fn)
{
    auto start = std::chrono::steady_clock::now();
    QueryLogEntry entry;
    entry.sql = sql;
    try {
        fn();
        entry.milliseconds = elapsedMs(start);
        log.add(entry);
    } catch (const std::exception& e) {
        entry.milliseconds = elapsedMs(start);
        entry.ok = false;
        entry.error = e.what();
        log.add(entry);
        throw;
    }
}

} // namespace

Connection::~Connection()
{
    close();
}

void Connection::requireOpen() const
{
    if (!driver_ || !driver_->isOpen()) throw DbError("connection is not open (call open() first)");
}

void Connection::open(const std::string& path) { openDriver("sqlite", path); }

void Connection::openDriver(const std::string& driverName, const std::string& dsn)
{
    close();
    std::unique_ptr<Driver> driver = DriverFactory::create(driverName);
    driver->open(dsn);
    driverName_ = driver->name();
    driver_ = std::move(driver);
}

void Connection::close()
{
    if (driver_) {
        driver_->close();
        driver_.reset();
    }
    driverName_.clear();
}

bool Connection::isOpen() const { return driver_ && driver_->isOpen(); }

void Connection::exec(const std::string& sql)
{
    requireOpen();

    auto start = std::chrono::steady_clock::now();
    QueryLogEntry entry;
    entry.sql = sql;
    try {
        driver_->exec(sql);
        entry.milliseconds = elapsedMs(start);
        entry.rows = driver_->changes();
        log_->add(entry);
    } catch (const std::exception& e) {
        entry.milliseconds = elapsedMs(start);
        entry.ok = false;
        entry.error = e.what();
        log_->add(entry);
        throw;
    }
}

ResultSet Connection::query(const std::string& sql, const std::vector<Value>& params)
{
    requireOpen();

    auto start = std::chrono::steady_clock::now();
    QueryLogEntry entry;
    entry.sql = sql;
    entry.params = params;
    try {
        ResultSet result = driver_->query(sql, params);
        entry.milliseconds = elapsedMs(start);
        // SELECT -> rows ki ginti; INSERT/UPDATE/DELETE -> affected rows
        entry.rows = result.columnCount() > 0 ? static_cast<long long>(result.rowCount()) : driver_->changes();
        log_->add(entry);
        return result;
    } catch (const std::exception& e) {
        entry.milliseconds = elapsedMs(start);
        entry.ok = false;
        entry.error = e.what();
        log_->add(entry);
        throw;
    }
}

PreparedStatement Connection::prepare(const std::string& sql)
{
    requireOpen();
    return PreparedStatement(driver_->prepare(sql), sql, log_);
}

long long Connection::lastInsertId() const
{
    requireOpen();
    return driver_->lastInsertId();
}

long long Connection::changes() const
{
    requireOpen();
    return driver_->changes();
}

void Connection::begin()
{
    requireOpen();
    runLogged(*log_, "BEGIN", [this]() { driver_->begin(); });
}

void Connection::commit()
{
    requireOpen();
    runLogged(*log_, "COMMIT", [this]() { driver_->commit(); });
}

void Connection::rollback()
{
    requireOpen();
    runLogged(*log_, "ROLLBACK", [this]() { driver_->rollback(); });
}

std::string Connection::checkSavepointName(const std::string& name)
{
    bool ok = !name.empty() && name.size() <= 64;
    for (std::size_t i = 0; ok && i < name.size(); ++i) {
        unsigned char ch = static_cast<unsigned char>(name[i]);
        bool letter = std::isalpha(ch) != 0 || ch == '_';
        bool digit = std::isdigit(ch) != 0;
        ok = (i == 0) ? letter : (letter || digit);
    }
    if (!ok) throw DbError("savepoint name is not a valid identifier: '" + name + "'");
    return name;
}

void Connection::savepoint(const std::string& name)
{
    requireOpen();
    std::string safe = checkSavepointName(name);
    runLogged(*log_, "SAVEPOINT " + safe, [this, &safe]() { driver_->savepoint(safe); });
}

void Connection::releaseSavepoint(const std::string& name)
{
    requireOpen();
    std::string safe = checkSavepointName(name);
    runLogged(*log_, "RELEASE SAVEPOINT " + safe, [this, &safe]() { driver_->releaseSavepoint(safe); });
}

void Connection::rollbackTo(const std::string& name)
{
    requireOpen();
    std::string safe = checkSavepointName(name);
    runLogged(*log_, "ROLLBACK TO SAVEPOINT " + safe, [this, &safe]() { driver_->rollbackTo(safe); });
}

void Connection::setLogging(bool on) { log_->setEnabled(on); }

bool Connection::logging() const { return log_->enabled(); }

void Connection::clearLog() { log_->clear(); }

} // namespace nova
