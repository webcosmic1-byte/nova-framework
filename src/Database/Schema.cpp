// ============================================================
//  Schema.cpp — schema builder (CREATE TABLE / ALTER TABLE / INDEX)
// ============================================================

#include <nova/Database/Schema.hpp>

#include <cctype>
#include <locale>
#include <sstream>
#include <utility>

namespace nova {

namespace {

std::string quote(const Dialect& dialect, const std::string& identifier)
{
    return dialect.quoteIdentifier(identifier);
}

std::string joinIdentifiers(const Dialect& dialect, const std::vector<std::string>& names)
{
    std::string out;
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (i > 0) {
            out += ", ";
        }
        out += quote(dialect, names[i]);
    }
    return out;
}

// MySQL string literal ke andar '\' escape character hai: DEFAULT 'C:\temp'
// me '\t' tab ban jaata hai aur 'foo\' closing quote kha jaata hai (syntax
// error ya DDL injection). SQLite/PostgreSQL me backslash normal character
// hai, isliye wahan purana output byte-identical rehta hai.
std::string mysqlEscapeText(const std::string& text)
{
    std::string out;
    out.reserve(text.size() + 8);
    for (char c : text) {
        switch (c) {
        case '\\': out += "\\\\"; break;
        case '\0': out += "\\0"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        // quote ko `''` se (backslash se nahi) — NO_BACKSLASH_ESCAPES me bhi safe
        case '\'': out += "''"; break;
        default: out.push_back(c); break;
        }
    }
    return out;
}

// DEFAULT ke liye literal — dialect ke hisaab se. SQLite/Postgres me wahi
// Schema::literal() jo pehle tha (output bilkul same), MySQL me extra escape.
std::string defaultLiteral(const Dialect& dialect, const Value& value)
{
    if (!dialect.isMySql() || value.type() != Value::Type::Text) {
        return Schema::literal(value);
    }
    return "'" + mysqlEscapeText(value.toText()) + "'";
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
        // precision(6) default tha -> 0.123456789 "0.123457" ban jaata tha.
        // 17 significant digits = poora round-trip (mysql::valueToLiteral jaisa).
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out.precision(17);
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

Column& Column::dialect(const Dialect& d)
{
    dialect_ = d;
    return *this;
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
    // Referential action DDL me seedha jaata hai — isliye whitelist zaroori.
    // (CASCADE / SET NULL / SET DEFAULT / RESTRICT / NO ACTION)
    std::string upper;
    upper.reserve(action.size());
    for (char c : action) {
        upper.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }
    std::size_t first = 0;
    while (first < upper.size() && upper[first] == ' ') ++first;
    std::size_t last = upper.size();
    while (last > first && upper[last - 1] == ' ') --last;
    upper = upper.substr(first, last - first);
    const bool allowed = upper == "CASCADE" || upper == "SET NULL" || upper == "SET DEFAULT" ||
                         upper == "RESTRICT" || upper == "NO ACTION";
    if (!allowed) {
        throw DbError("onDelete action allowed nahi hai: '" + action +
                      "' (CASCADE / SET NULL / SET DEFAULT / RESTRICT / NO ACTION)");
    }
    onDelete_ = upper;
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
    const std::string q = quote(dialect_, name_);
    const std::string type = autoIncrement_ ? dialect_.autoIncrementType() : type_;
    std::string out = q + " " + type;

    if (dialect_.isMySql()) {
        // MySQL: `id` BIGINT NOT NULL AUTO_INCREMENT PRIMARY KEY
        if (!nullable_ || autoIncrement_) {
            out += " NOT NULL";
        }
        if (autoIncrement_) {
            out += " AUTO_INCREMENT";
        }
        if (primary_) {
            out += " PRIMARY KEY";
        }
    } else {
        // SQLite / PostgreSQL: PRIMARY KEY pehle, phir AUTOINCREMENT (sirf SQLite)
        if (primary_) {
            out += " PRIMARY KEY";
        }
        if (autoIncrement_ && dialect_.isSqlite()) {
            out += " AUTOINCREMENT";
        }
        if (!nullable_ && !autoIncrement_) {
            out += " NOT NULL";
        }
    }
    if (unique_ && withUnique) {
        out += " UNIQUE";
    }
    if (hasDefault_) {
        // PostgreSQL boolean column par `DEFAULT 1` invalid hai (integer default
        // boolean column ke liye) -> TRUE/FALSE chahiye. SQLite/MySQL `1`/`0` hi lete hain.
        const bool boolColumn = type_ == dialect_.typeName(Dialect::ColumnType::Boolean);
        if (dialect_.isPostgres() && boolColumn && default_.type() == Value::Type::Int) {
            out += default_.toInt() != 0 ? " DEFAULT TRUE" : " DEFAULT FALSE";
        } else {
            // dialect ke hisaab se: MySQL me backslash escape hota hai
            out += " DEFAULT " + defaultLiteral(dialect_, default_);
        }
    }
    if (!refTable_.empty()) {
        out += " REFERENCES " + quote(dialect_, refTable_);
        if (!refColumn_.empty()) {
            out += "(" + quote(dialect_, refColumn_) + ")";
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
Table::Table(std::string name, bool alter, const Dialect& dialect)
    : dialect_(dialect), name_(std::move(name)), alter_(alter)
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
    columns_.back().dialect(dialect_);
    return columns_.back();
}

Column& Table::increments(const std::string& name)
{
    return push(name, dialect_.autoIncrementType(), true);
}

Column& Table::integer(const std::string& name)
{
    return push(name, dialect_.typeName(Dialect::ColumnType::Integer));
}

Column& Table::bigInteger(const std::string& name)
{
    return push(name, dialect_.typeName(Dialect::ColumnType::BigInteger));
}

Column& Table::string(const std::string& name, int length)
{
    if (length <= 0) {
        throw DbError("string ki length > 0 honi chahiye: " + name);
    }
    return push(name, dialect_.typeName(Dialect::ColumnType::String, length));
}

Column& Table::text(const std::string& name)
{
    return push(name, dialect_.typeName(Dialect::ColumnType::Text));
}

Column& Table::boolean(const std::string& name)
{
    return push(name, dialect_.typeName(Dialect::ColumnType::Boolean));
}

Column& Table::floatType(const std::string& name)
{
    return push(name, dialect_.typeName(Dialect::ColumnType::Float));
}

Column& Table::doubleType(const std::string& name)
{
    return push(name, dialect_.typeName(Dialect::ColumnType::Double));
}

Column& Table::decimal(const std::string& name, int precision, int scale)
{
    if (precision <= 0 || scale < 0 || scale > precision) {
        throw DbError("decimal(" + name + ") ka precision/scale galat hai");
    }
    return push(name, dialect_.typeName(Dialect::ColumnType::Decimal, 0, precision, scale));
}

Column& Table::timestamp(const std::string& name)
{
    return push(name, dialect_.typeName(Dialect::ColumnType::Timestamp));
}

Column& Table::datetime(const std::string& name)
{
    return push(name, dialect_.typeName(Dialect::ColumnType::DateTime));
}

Column& Table::json(const std::string& name)
{
    return push(name, dialect_.typeName(Dialect::ColumnType::Json));
}

Column& Table::blob(const std::string& name)
{
    return push(name, dialect_.typeName(Dialect::ColumnType::Blob));
}

Column& Table::raw(const std::string& name, const std::string& type)
{
    if (type.empty()) {
        throw DbError("raw column ka type khaali nahi ho sakta: " + name);
    }
    // Type string DDL me bina quote jaati hai — isliye sirf type-name ke legal
    // characters allow karo (quote/; -- jaise DDL injection wale nahi).
    for (char c : type) {
        const unsigned char u = static_cast<unsigned char>(c);
        const bool ok = std::isalnum(u) != 0 || c == ' ' || c == '_' || c == '(' || c == ')' ||
                        c == ',' || c == '[' || c == ']';
        if (!ok) {
            throw DbError("raw column ka type me '" + std::string(1, c) + "' allowed nahi hai: " + type);
        }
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
    out += quote(dialect_, name_) + " (";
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
        out += "PRIMARY KEY (" + joinIdentifiers(dialect_, tablePrimary_) + ")";
    }
    for (const std::vector<std::string>& group : tableUnique_) {
        if (!first) {
            out += ", ";
        }
        first = false;
        out += "UNIQUE (" + joinIdentifiers(dialect_, group) + ")";
    }
    for (const Foreign& fk : tableForeign_) {
        if (!first) {
            out += ", ";
        }
        first = false;
        out += "FOREIGN KEY (" + quote(dialect_, fk.column) + ") REFERENCES "
            + quote(dialect_, fk.refTable) + " (" + quote(dialect_, fk.refColumn) + ")";
    }
    out += ")";
    return out;
}

std::vector<std::string> Table::indexStatements() const
{
    // MySQL me CREATE INDEX IF NOT EXISTS nahi hota -> plain CREATE [UNIQUE] INDEX
    const std::string ine = dialect_.supportsIndexIfNotExists() ? "IF NOT EXISTS " : "";
    std::vector<std::string> out;
    if (!alter_) {
        // create me unique column inline UNIQUE hai; sirf index() alag statement maangta hai
        for (const Column& column : columns_) {
            if (column.isIndexed() && !column.isUnique() && !column.isPrimary()) {
                out.push_back("CREATE INDEX " + ine
                              + quote(dialect_, name_ + "_" + column.name() + "_index")
                              + " ON " + quote(dialect_, name_) + " ("
                              + quote(dialect_, column.name()) + ")");
            }
        }
    } else {
        for (const Column& column : columns_) {
            if (column.isUnique()) {
                out.push_back("CREATE UNIQUE INDEX " + ine
                              + quote(dialect_, name_ + "_" + column.name() + "_unique") + " ON "
                              + quote(dialect_, name_) + " (" + quote(dialect_, column.name()) + ")");
            } else if (column.isIndexed()) {
                out.push_back("CREATE INDEX " + ine
                              + quote(dialect_, name_ + "_" + column.name() + "_index") + " ON "
                              + quote(dialect_, name_) + " (" + quote(dialect_, column.name()) + ")");
            }
        }
    }
    for (const std::vector<std::string>& group : tableUnique_) {
        out.push_back("CREATE UNIQUE INDEX " + ine
                      + quote(dialect_, name_ + "_" + joinNames(group, "_") + "_unique") + " ON "
                      + quote(dialect_, name_) + " (" + joinIdentifiers(dialect_, group) + ")");
    }
    for (const std::vector<std::string>& group : tableIndex_) {
        out.push_back("CREATE INDEX " + ine
                      + quote(dialect_, name_ + "_" + joinNames(group, "_") + "_index") + " ON "
                      + quote(dialect_, name_) + " (" + joinIdentifiers(dialect_, group) + ")");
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
        const std::string dname = dialect_.name();
        if (!tablePrimary_.empty()) {
            throw DbError(dname + " ALTER TABLE me PRIMARY KEY jodna nahi hota (" + name_
                          + ") — table rebuild karo");
        }
        if (!tableForeign_.empty()) {
            throw DbError(dname + " ALTER TABLE me FOREIGN KEY jodna nahi hota (" + name_
                          + ") — column par .references() lagao ya table rebuild karo");
        }
        if (!dialect_.supportsAddColumn()) {
            throw DbError(dname + " me ALTER TABLE ADD COLUMN support nahi hai: " + name_);
        }
        for (const Column& column : columns_) {
            if (column.isPrimary()) {
                throw DbError(dname + " ALTER TABLE me PRIMARY KEY column nahi jod sakte: "
                              + name_ + "." + column.name());
            }
            if (column.isAutoIncrement() && !dialect_.supportsAddAutoIncrement()) {
                throw DbError(dname + " ALTER TABLE me AUTOINCREMENT column nahi jod sakte: "
                              + name_ + "." + column.name());
            }
            if (!column.isNullable() && !column.hasDefault()) {
                throw DbError("ADD COLUMN ko NOT NULL chahiye to default zaroori hai: "
                              + name_ + "." + column.name());
            }
            out.push_back("ALTER TABLE " + quote(dialect_, name_) + " ADD COLUMN "
                          + column.addColumnDefinition());
        }
        if (!renamed_.empty() && !dialect_.supportsRenameColumn()) {
            throw DbError(dname + " me ALTER TABLE RENAME COLUMN support nahi hai: " + name_);
        }
        for (const std::pair<std::string, std::string>& r : renamed_) {
            out.push_back("ALTER TABLE " + quote(dialect_, name_) + " RENAME COLUMN "
                          + quote(dialect_, r.first) + " TO " + quote(dialect_, r.second));
        }
        if (!dropped_.empty() && !dialect_.supportsDropColumn()) {
            throw DbError(dname + " me ALTER TABLE DROP COLUMN support nahi hai: " + name_);
        }
        for (const std::string& column : dropped_) {
            out.push_back("ALTER TABLE " + quote(dialect_, name_) + " DROP COLUMN "
                          + quote(dialect_, column));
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
    const std::vector<std::string> all = createStatements(conn.dialect(), table, blueprint);
    for (const std::string& stmt : all) {
        conn.exec(stmt);
    }
}

void Schema::table(Connection& conn, const std::string& table, const Blueprint& blueprint)
{
    const std::vector<std::string> all = alterStatements(conn.dialect(), table, blueprint);
    for (const std::string& stmt : all) {
        conn.exec(stmt);
    }
}

std::vector<std::string> Schema::createStatements(const Dialect& dialect, const std::string& table,
                                                  const Blueprint& blueprint)
{
    Table blueprintTable(table, false, dialect);
    blueprint(blueprintTable);
    return blueprintTable.statements();
}

std::vector<std::string> Schema::alterStatements(const Dialect& dialect, const std::string& table,
                                                 const Blueprint& blueprint)
{
    Table blueprintTable(table, true, dialect);
    blueprint(blueprintTable);
    return blueprintTable.statements();
}

void Schema::drop(Connection& conn, const std::string& table)
{
    validateIdentifier(table, "table name");
    conn.exec("DROP TABLE " + conn.dialect().quoteIdentifier(table));
}

void Schema::dropIfExists(Connection& conn, const std::string& table)
{
    validateIdentifier(table, "table name");
    conn.exec("DROP TABLE IF EXISTS " + conn.dialect().quoteIdentifier(table));
}

bool Schema::hasTable(Connection& conn, const std::string& table)
{
    validateIdentifier(table, "table name");
    return conn.dialect().hasTable(conn, table);
}

void Schema::rename(Connection& conn, const std::string& from, const std::string& to)
{
    validateIdentifier(from, "table name");
    validateIdentifier(to, "table name");
    const Dialect d = conn.dialect();
    conn.exec("ALTER TABLE " + d.quoteIdentifier(from) + " RENAME TO " + d.quoteIdentifier(to));
}

bool Schema::hasColumn(Connection& conn, const std::string& table, const std::string& column)
{
    validateIdentifier(table, "table name");
    validateIdentifier(column, "column name");
    return conn.dialect().hasColumn(conn, table, column);
}

std::vector<std::string> Schema::columns(Connection& conn, const std::string& table)
{
    validateIdentifier(table, "table name");
    return conn.dialect().columns(conn, table);
}

std::vector<std::string> Schema::tables(Connection& conn)
{
    return conn.dialect().tables(conn);
}

} // namespace nova
