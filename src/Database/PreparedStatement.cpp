// ============================================================
//  nova::PreparedStatement — implementation
// ============================================================

#include <nova/Database/DbError.hpp>
#include <nova/Database/PreparedStatement.hpp>

#include <chrono>

namespace nova {

namespace {

double elapsedMs(std::chrono::steady_clock::time_point start)
{
    auto now = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::milli>(now - start).count();
}

} // namespace

PreparedStatement::PreparedStatement(std::unique_ptr<Statement> statement, std::string sql, std::shared_ptr<QueryLog> log)
    : statement_(std::move(statement)), sql_(std::move(sql)), log_(std::move(log))
{
    if (!log_) log_ = std::make_shared<QueryLog>();
}

std::size_t PreparedStatement::parameterCount() const
{
    return statement_ ? statement_->parameterCount() : 0;
}

std::vector<std::string> PreparedStatement::columnNames() const
{
    return statement_ ? statement_->columns() : std::vector<std::string>();
}

std::size_t PreparedStatement::columnCount() const { return columnNames().size(); }

PreparedStatement& PreparedStatement::bind(std::size_t index, const Value& value)
{
    if (!statement_) throw DbError("statement is empty", 0, sql_);
    // index 1-based hai — pehle khud validate karo, warna bound_[index - 1]
    // out-of-bounds likh sakta hai (index == 0 par -1 -> huge size_t)
    const std::size_t params = statement_->parameterCount();
    if (index < 1 || index > params)
        throw DbError("bind index " + std::to_string(index) + " out of range (1.." +
                      std::to_string(params) + ")", 0, sql_);
    statement_->bind(index, value);
    if (bound_.size() < index) bound_.resize(index);
    bound_[index - 1] = value;
    return *this;
}

PreparedStatement& PreparedStatement::bindAll(const std::vector<Value>& params)
{
    for (std::size_t i = 0; i < params.size(); ++i) bind(i + 1, params[i]);
    return *this;
}

bool PreparedStatement::step()
{
    if (!statement_) throw DbError("statement is empty", 0, sql_);
    used_ = true;
    return statement_->step();
}

const Value& PreparedStatement::value(std::size_t column) const
{
    if (!statement_) throw DbError("statement is empty", 0, sql_);
    const std::vector<Value>& row = statement_->row();
    if (column >= row.size())
        throw DbError("column index out of range: " + std::to_string(column) +
                      " (row has " + std::to_string(row.size()) + " column(s))", 0, sql_);
    return row[column];
}

std::string PreparedStatement::getString(std::size_t column) const { return value(column).toText(); }

long long PreparedStatement::getInt(std::size_t column) const { return value(column).toInt(); }

double PreparedStatement::getDouble(std::size_t column) const { return value(column).toDouble(); }

bool PreparedStatement::isNull(std::size_t column) const { return value(column).isNull(); }

void PreparedStatement::requireBindings() const
{
    // reset() ke baad driver ki bindings saaf ho jaati hain; bina dobara bind
    // kiye chalane par saare parameter NULL chale jaate the — ab saaf error.
    if (statement_ && statement_->parameterCount() > 0 && bound_.empty())
        throw DbError("statement has " + std::to_string(statement_->parameterCount()) +
                      " parameter(s) but no value is bound", 0, sql_);
}

void PreparedStatement::reset()
{
    if (statement_) statement_->reset();
    bound_.clear();
    used_ = false;
}

void PreparedStatement::logRun(double ms, long long rows, bool ok, const std::string& error, const std::vector<Value>& params)
{
    if (!log_) return;
    QueryLogEntry entry;
    entry.sql = sql_;
    entry.params = params;
    entry.milliseconds = ms;
    entry.rows = rows;
    entry.ok = ok;
    entry.error = error;
    log_->add(entry);
}

long long PreparedStatement::execute()
{
    if (!statement_) throw DbError("statement is empty", 0, sql_);
    requireBindings();

    auto start = std::chrono::steady_clock::now();
    try {
        while (statement_->step()) {
        }
        long long rows = statement_->changes();
        logRun(elapsedMs(start), rows, true, "", bound_);
        reset();
        return rows;
    } catch (const std::exception& e) {
        logRun(elapsedMs(start), 0, false, e.what(), bound_);
        reset();
        throw;
    }
}

ResultSet PreparedStatement::query(const std::vector<Value>& params)
{
    if (!statement_) throw DbError("statement is empty", 0, sql_);

    if (!params.empty()) {
        statement_->reset();
        bound_.clear();
        bindAll(params);
    }
    requireBindings();

    auto start = std::chrono::steady_clock::now();
    try {
        std::vector<std::vector<Value>> rows;
        while (statement_->step()) rows.push_back(statement_->row());
        // Column naam step ke BAAD padho — MySQL text protocol me query
        // pehle step() par hi chalti hai, usse pehle columns() khaali aata hai.
        std::vector<std::string> columns = statement_->columns();

        ResultSet result(std::move(columns), std::move(rows));
        // SELECT -> rows ki ginti; DML -> affected rows
        long long count = result.columnCount() > 0 ? static_cast<long long>(result.rowCount())
                                                   : statement_->changes();
        logRun(elapsedMs(start), count, true, "", bound_);
        reset();
        return result;
    } catch (const std::exception& e) {
        logRun(elapsedMs(start), 0, false, e.what(), bound_);
        reset();
        throw;
    }
}

} // namespace nova
