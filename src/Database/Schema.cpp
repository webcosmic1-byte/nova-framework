// ============================================================
//  Schema.cpp — schema builder (CREATE TABLE / ALTER TABLE / INDEX)
// ============================================================

#include <nova/Database/Schema.hpp>

#include <cctype>
#include <sstream>
#include <utility>

namespace nova {

namespace {

std::string quote(const std::string& identifier)
{
    std::string out = "\"";
    for (char c : identifier) {
        if (c == '"') {
            out += "\"\"";
        } else {
            out += c;
        }
    }
    out += "\"";
    return out;
}

std::string joinIdentifiers(const std::vector<std::string>& names)
{
    std::string out;
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (i > 0) {
            out += ", ";
        }
        out += quote(names[i]);
    }
    return out;
}

std::string joinNames(const std::vector<std::string>& names, const char* sep)
{
    std::string out;
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (i > 0) {
            out += sep;
        }
        out += names[i];
    }
    return out;
}

} // namespace

// ------------------------------------------------------------
//  Schema helpers
// ------------------------------------------------------------
void Schema::validateIdentifier(const std::string& name, const char* what)
{
    if (name.empty()) {
        throw DbError(std::string(what) + " khaali nahi ho sakta");
    }
    if (name.size() > 64) {
        throw DbError(std::string(what) + " bahut lamba hai (max 64): " + name);
    }
    if (!(std::isalpha(static_cast<unsigned char>(name[0])) || name[0] == '_')) {
        throw DbError(std::string(what) + " ki shuruaat letter/underscore se honi chahiye: " + name);
    }
    for (char c : name) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (!(std::isalnum(u) || c == '_')) {
            throw DbError(std::string(what) + " me sirf [A-Za-z0-9_] chalega: " + name);
        }
    }
}

std::string Schema::literal(const Value& value)
{
    switch (value.type()) {
    case Value::Type::Null:
        return "NULL";
    case Value::Type::Int:
        return std::to_string(value.toInt());
    case Value::Type::Double: {
        std::ostringstream out;
        out << value.toDouble();
        return out.str();
    }
    case Value::Type::Text: {
        std::string out = "'";
        for (char c : value.toText()) {
            if (c == '\'') {
                out += "''";
            } else {
                out += c;
            }
        }
        out += "'";
        return out;
    }
    case Value::Type::Blob:
        return "X''";   // DEFAULT blob SQLite me bekaar hai; khaali blob
    }
    return "NULL";
}

// ------------------------------------------------------------
//  Column
// ------------------------------------------------------------
Column::Column(std::string name, std::string type, bool autoIncrement)
    : name_(std::move(name)), type_(std::move(type)), autoIncrement_(autoIncrement)
{
    if (autoIncrement_) {
        primary_ = true;
        nullable_ = false;
    }
}

Column& Column::nullable(bool on)
{
    nullable_ = on;
    return *this;
}

Column& Column::defaultTo(Value value)
{
    hasDefault_ = true;
    default_ = std::move(value);
    return *this;
}

Column& Column::unique()
{
    unique_ = true;
    return *this;
}

Column& Column::primary()
{
    primary_ = true;
    return *this;
}

Column& Column::index()
{
    index_ = true;
    return *this;
}

Column& Column::autoIncrement()
{
    autoIncrement_ = true;
    primary_ = true;
    return *this;
}

Column& Column::references(const std::string& table, const std::string& column)
{
    Schema::validateIdentifier(table, "foreign table");
    Schema::validateIdentifier(column, "foreign column");
    refTable_ = table;
    refColumn_ = column;
    return *this;
}

Column& Column::on(const std::string& column)
{
    Schema::validateIdentifier(column, "foreign column");
    refColumn_ = column;
    return *this;
}

Column& Column::onDelete(const std::string& action)
{
    if (action.empty()) {
        throw DbError("onDelete action khaali nahi ho sakta");
    }
    onDelete_ = action;
    return *this;
}

std::string Column::definition() const
{
    return definitionImpl(true);
}

std::string Column::addColumnDefinition() const
{
    return definitionImpl(false);
}

std::string Column::definitionImpl(bool withUnique) const
{
    std::string out = quote(name_) + " " + type_;
    if (primary_) {
        out += " PRIMARY KEY";
    }
    if (autoIncrement_) {
        out += " AUTOINCREMENT";
    }
    if (unique_ && withUnique) {
        out += " UNIQUE";
    }
    if (!nullable_ && !autoIncrement_) {
        out += " NOT NULL";
    }
    if (hasDefault_) {
        out += " DEFAULT " + Schema::literal(default_);
    }
    if (!refTable_.empty()) {
        out += " REFERENCES " + quote(refTable_);
        if (!refColumn_.empty()) {
            out += "(" + quote(refColumn_) + ")";
        }
        if (!onDelete_.empty()) {
            out += " ON DELETE " + onDelete_;
        }
    }
    return out;
}

// ------------------------------------------------------------
//  Table
// ------------------------------------------------------------
Table::Table(std::string name, bool alter) : name_(std::move(name)), alter_(alter)
{
    Schema::validateIdentifier(name_, "table name");
}

Table& Table::ifNotExists(bool on)
{
    ifNotExists_ = on;
    return *this;
}

Column& Table::push(std::string name, std::string type, bool autoIncrement)
{
    Schema::validateIdentifier(name, "column name");
    columns_.emplace_back(std::move(name), std::move(type), autoIncrement);
    return columns_.back();
}

Column& Table::increments(const std::string& name)
{
    return push(name, "INTEGER", true);
}

Column& Table::integer(const std::string& name)
{
    return push(name, "INTEGER");
}

Column& Table::bigInteger(const std::string& name)
{
    return push(name, "BIGINT");
}

Column& Table::string(const std::string& name, int length)
{
    if (length <= 0) {
        throw DbError("string ki length > 0 honi chahiye: " + name);
    }
    return push(name, "VARCHAR(" + std::to_string(length) + ")");
}

Column& Table::text(const std::string& name)
{
    return push(name, "TEXT");
}

Column& Table::boolean(const std::string& name)
{
    return push(name, "BOOLEAN");
}

Column& Table::floatType(const std::string& name)
{
    return push(name, "FLOAT");
}

Column& Table::doubleType(const std::string& name)
{
    return push(name, "DOUBLE");
}

Column& Table::decimal(const std::string& name, int precision, int scale)
{
    if (precision <= 0 || scale < 0 || scale > precision) {
        throw DbError("decimal(" + name + ") ka precision/scale galat hai");
    }
    return push(name, "DECIMAL(" + std::to_string(precision) + ", " + std::to_string(scale) + ")");
}

Column& Table::timestamp(const std::string& name)
{
    return push(name, "TIMESTAMP");
}

Column& Table::datetime(const std::string& name)
{
    return push(name, "DATETIME");
}

Column& Table::json(const std::string& name)
{
    return push(name, "JSON");
}

Column& Table::blob(const std::string& name)
{
    return push(name, "BLOB");
}

Column& Table::raw(const std::string& name, const std::string& type)
{
    if (type.empty()) {
        throw DbError("raw column ka type khaali nahi ho sakta: " + name);
    }
    return push(name, type);
}

Table& Table::primary(const std::vector<std::string>& columns)
{
    if (columns.empty()) {
        throw DbError("primary() me kam se kam ek column chahiye");
    }
    for (const std::string& c : columns) {
        Schema::validateIdentifier(c, "column name");
    }
    tablePrimary_ = columns;
    return *this;
}

Table& Table::unique(const std::vector<std::string>& columns)
{
    if (columns.empty()) {
        throw DbError("unique() me kam se kam ek column chahiye");
    }
    for (const std::string& c : columns) {
        Schema::validateIdentifier(c, "column name");
    }
    tableUnique_.push_back(columns);
    return *this;
}

Table& Table::index(const std::vector<std::string>& columns)
{
    if (columns.empty()) {
        throw DbError("index() me kam se kam ek column chahiye");
    }
    for (const std::string& c : columns) {
        Schema::validateIdentifier(c, "column name");
    }
    tableIndex_.push_back(columns);
    return *this;
}

Table& Table::foreign(const std::string& column, const std::string& refTable,
                      const std::string& refColumn)
{
    Schema::validateIdentifier(column, "column name");
    Schema::validateIdentifier(refTable, "foreign table");
    Schema::validateIdentifier(refColumn, "foreign column");
    tableForeign_.push_back(Foreign{column, refTable, refColumn});
    return *this;
}

Table& Table::dropColumn(const std::string& name)
{
    Schema::validateIdentifier(name, "column name");
    dropped_.push_back(name);
    return *this;
}

Table& Table::renameColumn(const std::string& from, const std::string& to)
{
    Schema::validateIdentifier(from, "column name");
    Schema::validateIdentifier(to, "column name");
    renamed_.emplace_back(from, to);
    return *this;
}

std::string Table::createSql() const
{
    if (alter_) {
        throw DbError("createSql() alter blueprint par nahi chalta: " + name_);
    }
    std::string out = "CREATE TABLE ";
    if (ifNotExists_) {
        out += "IF NOT EXISTS ";
    }
    out += quote(name_) + " (";
    bool first = true;
    for (const Column& column : columns_) {
        if (!first) {
            out += ", ";
        }
        first = false;
        out += column.definition();
    }
    if (!tablePrimary_.empty()) {
        if (!first) {
            out += ", ";
        }
        first = false;
        out += "PRIMARY KEY (" + joinIdentifiers(tablePrimary_) + ")";
    }
    for (const std::vector<std::string>& group : tableUnique_) {
        if (!first) {
            out += ", ";
        }
        first = false;
        out += "UNIQUE (" + joinIdentifiers(group) + ")";
    }
    for (const Foreign& fk : tableForeign_) {
        if (!first) {
            out += ", ";
        }
        first = false;
        out += "FOREIGN KEY (" + quote(fk.column) + ") REFERENCES " + quote(fk.refTable)
            + " (" + quote(fk.refColumn) + ")";
    }
    out += ")";
    return out;
}

std::vector<std::string> Table::indexStatements() const
{
    std::vector<std::string> out;
    if (!alter_) {
        // create me unique column inline UNIQUE hai; sirf index() alag statement maangta hai
        for (const Column& column : columns_) {
            if (column.isIndexed() && !column.isUnique() && !column.isPrimary()) {
                out.push_back("CREATE INDEX IF NOT EXISTS " + quote(name_ + "_" + column.name() + "_index")
                              + " ON " + quote(name_) + " (" + quote(column.name()) + ")");
            }
        }
    } else {
        for (const Column& column : columns_) {
            if (column.isUnique()) {
                out.push_back("CREATE UNIQUE INDEX IF NOT EXISTS "
                              + quote(name_ + "_" + column.name() + "_unique") + " ON " + quote(name_)
                              + " (" + quote(column.name()) + ")");
            } else if (column.isIndexed()) {
                out.push_back("CREATE INDEX IF NOT EXISTS " + quote(name_ + "_" + column.name() + "_index")
                              + " ON " + quote(name_) + " (" + quote(column.name()) + ")");
            }
        }
    }
    for (const std::vector<std::string>& group : tableUnique_) {
        out.push_back("CREATE UNIQUE INDEX IF NOT EXISTS "
                      + quote(name_ + "_" + joinNames(group, "_") + "_unique") + " ON " + quote(name_)
                      + " (" + joinIdentifiers(group) + ")");
    }
    for (const std::vector<std::string>& group : tableIndex_) {
        out.push_back("CREATE INDEX IF NOT EXISTS "
                      + quote(name_ + "_" + joinNames(group, "_") + "_index") + " ON " + quote(name_)
                      + " (" + joinIdentifiers(group) + ")");
    }
    return out;
}

std::vector<std::string> Table::statements() const
{
    std::vector<std::string> out;
    if (!alter_) {
        if (columns_.empty()) {
            throw DbError("table " + name_ + " me koi column nahi");
        }
        out.push_back(createSql());
    } else {
        if (!tablePrimary_.empty()) {
            throw DbError("SQLite ALTER TABLE me PRIMARY KEY jodna nahi hota (" + name_
                          + ") — table rebuild karo");
        }
        if (!tableForeign_.empty()) {
            throw DbError("SQLite ALTER TABLE me FOREIGN KEY jodna nahi hota (" + name_
                          + ") — column par .references() lagao ya table rebuild karo");
        }
        for (const Column& column : columns_) {
            if (column.isPrimary()) {
                throw DbError("SQLite ALTER TABLE me PRIMARY KEY column nahi jod sakte: "
                              + name_ + "." + column.name());
            }
            if (column.isAutoIncrement()) {
                throw DbError("SQLite ALTER TABLE me AUTOINCREMENT column nahi jod sakte: "
                              + name_ + "." + column.name());
            }
            if (!column.isNullable() && !column.hasDefault()) {
                throw DbError("ADD COLUMN ko NOT NULL chahiye to default zaroori hai: "
                              + name_ + "." + column.name());
            }
            out.push_back("ALTER TABLE " + quote(name_) + " ADD COLUMN " + column.addColumnDefinition());
        }
        for (const std::pair<std::string, std::string>& r : renamed_) {
            out.push_back("ALTER TABLE " + quote(name_) + " RENAME COLUMN " + quote(r.first)
                          + " TO " + quote(r.second));
        }
        for (const std::string& column : dropped_) {
            out.push_back("ALTER TABLE " + quote(name_) + " DROP COLUMN " + quote(column));
        }
    }
    for (const std::string& stmt : indexStatements()) {
        out.push_back(stmt);
    }
    return out;
}

std::string Table::toSql() const
{
    const std::vector<std::string> all = statements();
    std::string out;
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (i > 0) {
            out += ";\n";
        }
        out += all[i];
    }
    return out;
}

// ------------------------------------------------------------
//  Schema (static API)
// ------------------------------------------------------------
void Schema::create(Connection& conn, const std::string& table, const Blueprint& blueprint)
{
    Table blueprintTable(table, false);
    blueprint(blueprintTable);
    const std::vector<std::string> all = blueprintTable.statements();
    for (const std::string& stmt : all) {
        conn.exec(stmt);
    }
}

void Schema::table(Connection& conn, const std::string& table, const Blueprint& blueprint)
{
    Table blueprintTable(table, true);
    blueprint(blueprintTable);
    const std::vector<std::string> all = blueprintTable.statements();
    for (const std::string& stmt : all) {
        conn.exec(stmt);
    }
}

void Schema::drop(Connection& conn, const std::string& table)
{
    validateIdentifier(table, "table name");
    conn.exec("DROP TABLE " + quote(table));
}

void Schema::dropIfExists(Connection& conn, const std::string& table)
{
    validateIdentifier(table, "table name");
    conn.exec("DROP TABLE IF EXISTS " + quote(table));
}

bool Schema::hasTable(Connection& conn, const std::string& table)
{
    validateIdentifier(table, "table name");
    ResultSet rs = conn.query(
        "SELECT name FROM sqlite_master WHERE type = 'table' AND name = ?", {table});
    return !rs.empty();
}

void Schema::rename(Connection& conn, const std::string& from, const std::string& to)
{
    validateIdentifier(from, "table name");
    validateIdentifier(to, "table name");
    conn.exec("ALTER TABLE " + quote(from) + " RENAME TO " + quote(to));
}

bool Schema::hasColumn(Connection& conn, const std::string& table, const std::string& column)
{
    const std::vector<std::string> names = columns(conn, table);
    for (const std::string& name : names) {
        if (name == column) {
            return true;
        }
    }
    return false;
}

std::vector<std::string> Schema::columns(Connection& conn, const std::string& table)
{
    validateIdentifier(table, "table name");
    ResultSet rs = conn.query("PRAGMA table_info(" + quote(table) + ")");
    std::vector<std::string> out;
    for (std::size_t i = 0; i < rs.rowCount(); ++i) {
        out.push_back(rs.row(i).getString("name"));
    }
    return out;
}

std::vector<std::string> Schema::tables(Connection& conn)
{
    ResultSet rs = conn.query(
        "SELECT name FROM sqlite_master WHERE type = 'table' AND name NOT LIKE 'sqlite_%' ORDER BY name");
    std::vector<std::string> out;
    for (std::size_t i = 0; i < rs.rowCount(); ++i) {
        out.push_back(rs.row(i).getString("name"));
    }
    return out;
}

} // namespace nova
