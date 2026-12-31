// ============================================================
//  nova::QueryBuilder — implementation
//
//  SQL yahan banti hai; value kabhi string me nahi ghusati — har value
//  `?` ka binding ban jaati hai. Identifiers aur operators pehle check
//  hote hain (galat naam -> nova::DbError).
// ============================================================

#include <nova/Database/QueryBuilder.hpp>

#include <nova/Database/Connection.hpp>

#include <cctype>

namespace nova {

namespace {

std::string upper(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// table/column ka naam: sirf letters, digits, _ . * (aur "users.id" jaisa)
void checkIdentifier(const std::string& name, const char* what)
{
    if (name.empty()) throw DbError(std::string("QueryBuilder: ") + what + " khaali hai");
    for (char c : name) {
        unsigned char u = static_cast<unsigned char>(c);
        bool ok = std::isalnum(u) != 0 || c == '_' || c == '.' || c == '*';
        if (!ok)
            throw DbError(std::string("QueryBuilder: ") + what + " me galat character: \"" + name + "\"");
    }
}

// operator whitelist: = != <> < > <= >= LIKE NOT LIKE
void checkOperator(const std::string& op, const char* what)
{
    const std::string u = upper(op);
    const bool ok = (u == "=" || u == "!=" || u == "<>" || u == "<" || u == ">" || u == "<=" ||
                     u == ">=" || u == "LIKE" || u == "NOT LIKE");
    if (!ok) throw DbError(std::string("QueryBuilder: ") + what + " me galat operator: \"" + op + "\"");
}

} // namespace

// ---- constructor ----

QueryBuilder::QueryBuilder(Connection& connection) : conn_(&connection) {}
QueryBuilder::QueryBuilder(Connection* connection) : conn_(connection) {}

Connection* QueryBuilder::requireConn() const
{
    if (conn_ == nullptr)
        throw DbError("QueryBuilder: koi connection nahi (standalone builder sirf SQL banata hai)");
    return conn_;
}

// ---- FROM / columns ----

QueryBuilder& QueryBuilder::table(const std::string& name)
{
    checkIdentifier(name, "table");
    table_ = name;
    return *this;
}

QueryBuilder& QueryBuilder::select(std::initializer_list<std::string> columns)
{
    for (const std::string& column : columns) {
        checkIdentifier(column, "select column");
        columns_.push_back(column);
    }
    return *this;
}

QueryBuilder& QueryBuilder::distinct(bool on)
{
    distinct_ = on;
    return *this;
}

// ---- WHERE ----

QueryBuilder& QueryBuilder::where(const std::string& column, const std::string& op, const Value& value)
{
    checkIdentifier(column, "where column");
    checkOperator(op, "where");
    wheres_.push_back(Condition{column + " " + op + " ?", {value}, false});
    return *this;
}

QueryBuilder& QueryBuilder::where(const std::string& column, const Value& value)
{
    return where(column, "=", value);
}

QueryBuilder& QueryBuilder::orWhere(const std::string& column, const std::string& op, const Value& value)
{
    checkIdentifier(column, "orWhere column");
    checkOperator(op, "orWhere");
    wheres_.push_back(Condition{column + " " + op + " ?", {value}, true});
    return *this;
}

QueryBuilder& QueryBuilder::orWhere(const std::string& column, const Value& value)
{
    return orWhere(column, "=", value);
}

QueryBuilder& QueryBuilder::whereIn(const std::string& column, const std::vector<Value>& values)
{
    checkIdentifier(column, "whereIn column");
    if (values.empty()) {
        // IN () SQL me galat hai — hamesha-jhooth condition
        wheres_.push_back(Condition{"1 = 0", {}, false});
        return *this;
    }
    std::string sql = column + " IN (";
    for (std::size_t i = 0; i < values.size(); ++i) sql += (i == 0 ? "?" : ", ?");
    sql += ")";
    wheres_.push_back(Condition{sql, values, false});
    return *this;
}

QueryBuilder& QueryBuilder::whereNotIn(const std::string& column, const std::vector<Value>& values)
{
    checkIdentifier(column, "whereNotIn column");
    if (values.empty()) {
        wheres_.push_back(Condition{"1 = 1", {}, false});
        return *this;
    }
    std::string sql = column + " NOT IN (";
    for (std::size_t i = 0; i < values.size(); ++i) sql += (i == 0 ? "?" : ", ?");
    sql += ")";
    wheres_.push_back(Condition{sql, values, false});
    return *this;
}

QueryBuilder& QueryBuilder::orWhereIn(const std::string& column, const std::vector<Value>& values)
{
    checkIdentifier(column, "orWhereIn column");
    if (values.empty()) {
        wheres_.push_back(Condition{"1 = 0", {}, true});
        return *this;
    }
    std::string sql = column + " IN (";
    for (std::size_t i = 0; i < values.size(); ++i) sql += (i == 0 ? "?" : ", ?");
    sql += ")";
    wheres_.push_back(Condition{sql, values, true});
    return *this;
}

QueryBuilder& QueryBuilder::whereNull(const std::string& column)
{
    checkIdentifier(column, "whereNull column");
    wheres_.push_back(Condition{column + " IS NULL", {}, false});
    return *this;
}

QueryBuilder& QueryBuilder::whereNotNull(const std::string& column)
{
    checkIdentifier(column, "whereNotNull column");
    wheres_.push_back(Condition{column + " IS NOT NULL", {}, false});
    return *this;
}

QueryBuilder& QueryBuilder::orWhereNull(const std::string& column)
{
    checkIdentifier(column, "orWhereNull column");
    wheres_.push_back(Condition{column + " IS NULL", {}, true});
    return *this;
}

QueryBuilder& QueryBuilder::whereRaw(const std::string& sql, const std::vector<Value>& params)
{
    if (sql.empty()) throw DbError("QueryBuilder: whereRaw ka SQL khaali hai");
    wheres_.push_back(Condition{sql, params, false});
    return *this;
}

QueryBuilder& QueryBuilder::orWhereRaw(const std::string& sql, const std::vector<Value>& params)
{
    if (sql.empty()) throw DbError("QueryBuilder: orWhereRaw ka SQL khaali hai");
    wheres_.push_back(Condition{sql, params, true});
    return *this;
}

// ---- JOIN ----

QueryBuilder& QueryBuilder::join(const std::string& table, const std::string& left, const std::string& op,
                                 const std::string& right)
{
    checkIdentifier(table, "join table");
    checkIdentifier(left, "join left column");
    checkIdentifier(right, "join right column");
    checkOperator(op, "join");
    joins_.push_back(JoinClause{"INNER", table, left, op, right});
    return *this;
}

QueryBuilder& QueryBuilder::leftJoin(const std::string& table, const std::string& left, const std::string& op,
                                     const std::string& right)
{
    checkIdentifier(table, "leftJoin table");
    checkIdentifier(left, "leftJoin left column");
    checkIdentifier(right, "leftJoin right column");
    checkOperator(op, "leftJoin");
    joins_.push_back(JoinClause{"LEFT", table, left, op, right});
    return *this;
}

// ---- GROUP BY / HAVING / ORDER BY / LIMIT ----

QueryBuilder& QueryBuilder::groupBy(const std::string& column)
{
    checkIdentifier(column, "groupBy column");
    groups_.push_back(column);
    return *this;
}

QueryBuilder& QueryBuilder::groupBy(std::initializer_list<std::string> columns)
{
    for (const std::string& column : columns) groupBy(column);
    return *this;
}

QueryBuilder& QueryBuilder::having(const std::string& column, const std::string& op, const Value& value)
{
    checkIdentifier(column, "having column");
    checkOperator(op, "having");
    havings_.push_back(Condition{column + " " + op + " ?", {value}, false});
    return *this;
}

QueryBuilder& QueryBuilder::having(const std::string& column, const Value& value)
{
    return having(column, "=", value);
}

QueryBuilder& QueryBuilder::havingRaw(const std::string& sql, const std::vector<Value>& params)
{
    if (sql.empty()) throw DbError("QueryBuilder: havingRaw ka SQL khaali hai");
    havings_.push_back(Condition{sql, params, false});
    return *this;
}

QueryBuilder& QueryBuilder::orderBy(const std::string& column, Order order)
{
    checkIdentifier(column, "orderBy column");
    orders_.push_back(column + (order == Order::Desc ? " DESC" : " ASC"));
    return *this;
}

QueryBuilder& QueryBuilder::orderBy(const std::string& column, const std::string& direction)
{
    const std::string d = upper(direction);
    if (d != "ASC" && d != "DESC")
        throw DbError("QueryBuilder: orderBy direction sirf \"asc\"/\"desc\": \"" + direction + "\"");
    return orderBy(column, d == "DESC" ? Order::Desc : Order::Asc);
}

QueryBuilder& QueryBuilder::limit(std::size_t rows)
{
    limit_ = static_cast<long long>(rows);
    return *this;
}

QueryBuilder& QueryBuilder::offset(std::size_t rows)
{
    offset_ = static_cast<long long>(rows);
    return *this;
}

// ---- build-only setters ----

QueryBuilder& QueryBuilder::setInsert(const QueryRow& row)
{
    mode_ = Mode::Insert;
    insertRows_.clear();
    insertRows_.push_back(row);
    return *this;
}

QueryBuilder& QueryBuilder::setInsertRows(const std::vector<QueryRow>& rows)
{
    mode_ = Mode::Insert;
    insertRows_ = rows;
    return *this;
}

QueryBuilder& QueryBuilder::setValues(const QueryRow& values)
{
    mode_ = Mode::Update;
    updateValues_ = values;
    return *this;
}

QueryBuilder& QueryBuilder::setDelete()
{
    mode_ = Mode::Delete;
    return *this;
}

QueryBuilder& QueryBuilder::raw(const std::string& sql, const std::vector<Value>& params)
{
    if (sql.empty()) throw DbError("QueryBuilder: raw ka SQL khaali hai");
    mode_ = Mode::Raw;
    rawSql_ = sql;
    rawParams_ = params;
    return *this;
}

// ---- SQL generation ----

void QueryBuilder::appendWheres(std::string& sql, std::vector<Value>& binds) const
{
    for (std::size_t i = 0; i < wheres_.size(); ++i) {
        const Condition& c = wheres_[i];
        if (i == 0)
            sql += " WHERE ";
        else
            sql += (c.isOr ? " OR " : " AND ");
        sql += "(" + c.sql + ")";
        binds.insert(binds.end(), c.params.begin(), c.params.end());
    }
}

void QueryBuilder::appendHavings(std::string& sql, std::vector<Value>& binds) const
{
    for (std::size_t i = 0; i < havings_.size(); ++i) {
        const Condition& c = havings_[i];
        sql += (i == 0 ? " HAVING " : " AND ");
        sql += "(" + c.sql + ")";
        binds.insert(binds.end(), c.params.begin(), c.params.end());
    }
}

std::string QueryBuilder::buildSelect(const std::string& columns, bool forceLimitOne, bool includeOrder,
                                      std::vector<Value>& binds) const
{
    if (table_.empty()) throw DbError("QueryBuilder: table() pehle set karo");

    std::string sql = "SELECT ";
    if (distinct_) sql += "DISTINCT ";

    if (!columns.empty()) {
        sql += columns;
    } else if (columns_.empty()) {
        sql += "*";
    } else {
        for (std::size_t i = 0; i < columns_.size(); ++i) sql += (i == 0 ? "" : ", ") + columns_[i];
    }

    sql += " FROM " + table_;

    for (const JoinClause& j : joins_)
        sql += " " + j.type + " JOIN " + j.table + " ON " + j.left + " " + j.op + " " + j.right;

    appendWheres(sql, binds);

    if (!groups_.empty()) {
        sql += " GROUP BY ";
        for (std::size_t i = 0; i < groups_.size(); ++i) sql += (i == 0 ? "" : ", ") + groups_[i];
    }
    appendHavings(sql, binds);

    if (includeOrder && !orders_.empty()) {
        sql += " ORDER BY ";
        for (std::size_t i = 0; i < orders_.size(); ++i) sql += (i == 0 ? "" : ", ") + orders_[i];
    }

    if (forceLimitOne) {
        sql += " LIMIT 1";
        // pehle offset() ignore hota tha -> offset(5).first() row 1 deta tha
        if (offset_ >= 0) sql += " OFFSET " + std::to_string(offset_);
    } else if (includeOrder) {
        if (limit_ >= 0) sql += " LIMIT " + std::to_string(limit_);
        if (offset_ >= 0) {
            // `LIMIT -1` sirf SQLite ka idiom hai; PostgreSQL use reject karta
            // hai aur MySQL syntax error deta hai. Wahan akela OFFSET chalega.
            const bool sqliteDialect = conn_ == nullptr || conn_->dialect().isSqlite();
            if (limit_ < 0 && sqliteDialect) sql += " LIMIT -1";
            sql += " OFFSET " + std::to_string(offset_);
        }
    }
    return sql;
}

std::string QueryBuilder::buildInsert(std::vector<Value>& binds) const
{
    if (table_.empty()) throw DbError("QueryBuilder: table() pehle set karo");
    if (insertRows_.empty()) throw DbError("QueryBuilder: insert ke liye row khaali hai");

    const QueryRow& first = insertRows_.front();
    if (first.empty()) throw DbError("QueryBuilder: insert row me koi column nahi");

    std::string sql = "INSERT INTO " + table_ + " (";
    for (std::size_t i = 0; i < first.size(); ++i) {
        checkIdentifier(first[i].first, "insert column");
        sql += (i == 0 ? "" : ", ") + first[i].first;
    }
    sql += ") VALUES ";

    for (std::size_t r = 0; r < insertRows_.size(); ++r) {
        const QueryRow& row = insertRows_[r];
        if (row.size() != first.size())
            throw DbError("QueryBuilder: multi-row insert me har row ke columns barabar hone chahiye");
        for (std::size_t i = 0; i < row.size(); ++i) {
            if (row[i].first != first[i].first)
                throw DbError("QueryBuilder: multi-row insert me column order same hona chahiye (\"" +
                              row[i].first + "\" vs \"" + first[i].first + "\")");
        }
        sql += (r == 0 ? "(" : ", (");
        for (std::size_t i = 0; i < row.size(); ++i) {
            sql += (i == 0 ? "?" : ", ?");
            binds.push_back(row[i].second);
        }
        sql += ")";
    }
    return sql;
}

std::string QueryBuilder::buildUpdate(std::vector<Value>& binds) const
{
    if (table_.empty()) throw DbError("QueryBuilder: table() pehle set karo");
    if (updateValues_.empty()) throw DbError("QueryBuilder: update ke liye koi value nahi");

    std::string sql = "UPDATE " + table_ + " SET ";
    for (std::size_t i = 0; i < updateValues_.size(); ++i) {
        checkIdentifier(updateValues_[i].first, "update column");
        sql += (i == 0 ? "" : ", ") + updateValues_[i].first + " = ?";
        binds.push_back(updateValues_[i].second);
    }
    appendWheres(sql, binds);
    return sql;
}

std::string QueryBuilder::buildDelete(std::vector<Value>& binds) const
{
    if (table_.empty()) throw DbError("QueryBuilder: table() pehle set karo");
    std::string sql = "DELETE FROM " + table_;
    appendWheres(sql, binds);
    return sql;
}

std::string QueryBuilder::buildCurrent(std::vector<Value>& binds) const
{
    switch (mode_) {
    case Mode::Insert: return buildInsert(binds);
    case Mode::Update: return buildUpdate(binds);
    case Mode::Delete: return buildDelete(binds);
    case Mode::Raw: binds = rawParams_; return rawSql_;
    case Mode::Select: break;
    }
    return buildSelect("", false, true, binds);
}

std::string QueryBuilder::toSql() const
{
    std::vector<Value> binds;
    return buildCurrent(binds);
}

std::vector<Value> QueryBuilder::bindings() const
{
    std::vector<Value> binds;
    buildCurrent(binds);
    return binds;
}

// ---- execute ----

ResultSet QueryBuilder::get()
{
    Connection* conn = requireConn();
    if (mode_ == Mode::Raw) return conn->query(rawSql_, rawParams_);
    if (mode_ != Mode::Select)
        throw DbError("QueryBuilder: get() sirf SELECT ke liye hai (insert/update/remove use karo)");
    std::vector<Value> binds;
    const std::string sql = buildSelect("", false, true, binds);
    return conn->query(sql, binds);
}

ResultSet QueryBuilder::first()
{
    Connection* conn = requireConn();
    if (mode_ == Mode::Raw) return conn->query(rawSql_, rawParams_);
    if (mode_ != Mode::Select)
        throw DbError("QueryBuilder: first() sirf SELECT ke liye hai");
    std::vector<Value> binds;
    const std::string sql = buildSelect("", true, true, binds);
    return conn->query(sql, binds);
}

long long QueryBuilder::runWrite(const std::string& sql, const std::vector<Value>& binds, bool wantInsertId)
{
    Connection* conn = requireConn();
    conn->query(sql, binds);
    return wantInsertId ? conn->lastInsertId() : conn->changes();
}

long long QueryBuilder::insert(const QueryRow& row)
{
    setInsert(row);
    std::vector<Value> binds;
    const std::string sql = buildInsert(binds);
    return runWrite(sql, binds, true);
}

long long QueryBuilder::insertRows(const std::vector<QueryRow>& rows)
{
    setInsertRows(rows);
    std::vector<Value> binds;
    const std::string sql = buildInsert(binds);
    return runWrite(sql, binds, false);
}

long long QueryBuilder::update(const QueryRow& values)
{
    setValues(values);
    std::vector<Value> binds;
    const std::string sql = buildUpdate(binds);
    return runWrite(sql, binds, false);
}

long long QueryBuilder::remove()
{
    setDelete();
    std::vector<Value> binds;
    const std::string sql = buildDelete(binds);
    return runWrite(sql, binds, false);
}

long long QueryBuilder::count()
{
    Connection* conn = requireConn();
    if (mode_ != Mode::Select)
        throw DbError("QueryBuilder: count() sirf SELECT ke liye hai");
    if (!groups_.empty() || !havings_.empty() || distinct_) return static_cast<long long>(get().rowCount());

    std::vector<Value> binds;
    const std::string sql = buildSelect("COUNT(*) AS nova_count", false, false, binds);
    const ResultSet rs = conn->query(sql, binds);
    if (rs.empty()) return 0;
    return rs.row(0).getInt(0);
}

bool QueryBuilder::exists()
{
    Connection* conn = requireConn();
    if (mode_ != Mode::Select) throw DbError("QueryBuilder: exists() sirf SELECT ke liye hai");
    std::vector<Value> binds;
    const std::string sql = buildSelect("1", true, false, binds);
    const ResultSet rs = conn->query(sql, binds);
    return !rs.empty();
}

} // namespace nova
