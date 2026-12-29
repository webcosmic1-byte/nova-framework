#pragma once

// ============================================================
//  nova::Schema — Laravel jaisa schema builder (SQLite ke liye)
//
//      #include <nova/Database.hpp>
//
//      nova::Connection db;
//      db.open(":memory:");
//
//      nova::Schema::create(db, "users", [](nova::Table& t) {
//          t.increments();                          // id INTEGER PRIMARY KEY AUTOINCREMENT
//          t.string("name", 100).nullable();
//          t.string("email").unique();
//          t.integer("age").defaultTo(18);
//          t.boolean("active").defaultTo(true);
//          t.text("bio").nullable();
//          t.decimal("balance", 10, 2).defaultTo(0.0);
//          t.timestamp("created_at").nullable();
//          t.integer("team_id").nullable();
//          t.foreign("team_id", "teams");           // REFERENCES "teams"("id")
//      });
//
//      nova::Schema::table(db, "users", [](nova::Table& t) {   // ALTER TABLE
//          t.string("nickname").nullable();
//          t.integer("score").defaultTo(0);
//      });
//
//      nova::Schema::hasTable(db, "users");         // true
//      nova::Schema::hasColumn(db, "users", "age"); // true
//      nova::Schema::rename(db, "users", "people");
//      nova::Schema::dropIfExists(db, "people");
//
//  SQLite me ALTER TABLE chhota hai, isliye:
//      support: ADD COLUMN, RENAME TABLE, RENAME COLUMN, DROP COLUMN
//      (DROP COLUMN ke liye SQLite >= 3.35 chahiye), CREATE INDEX
//      support nahi: table-level PRIMARY KEY / FOREIGN KEY ko baad me
//      jodna -> clear nova::DbError (poora table rebuild karna padega,
//      wo ye builder nahi karta — docs/database.md me likha hai).
//
//  Column default se NULL allowed hai (nullable() likhna optional hai);
//  NOT NULL chahiye to `.nullable(false)` bolo.
// ============================================================

#include <functional>
#include <string>
#include <vector>

#include <nova/Database/Connection.hpp>
#include <nova/Database/DbError.hpp>
#include <nova/Database/Dialect.hpp>
#include <nova/Database/Value.hpp>

namespace nova {

// ------------------------------------------------------------
//  Column — ek column + uske modifiers (chain me lagao)
// ------------------------------------------------------------
class Column {
public:
    Column(std::string name, std::string type, bool autoIncrement = false);
    // dialect ke hisaab se definition banti hai (default: SQLite)
    Column& dialect(const Dialect& d);
    const Dialect& dialect() const { return dialect_; }

    // ---- modifiers ----
    Column& nullable(bool on = true);       // default: nullable
    Column& notNull() { return nullable(false); }
    Column& defaultTo(Value value);         // DEFAULT ?
    Column& defaultValue(Value value) { return defaultTo(std::move(value)); }
    Column& unique();                       // UNIQUE (ya CREATE UNIQUE INDEX)
    Column& primary();                      // PRIMARY KEY
    Column& index();                        // CREATE INDEX
    Column& autoIncrement();                // AUTOINCREMENT (INTEGER PRIMARY KEY only)
    // foreign key: t.integer("team_id").references("teams")  ya
    //              t.integer("team_id").references("teams").on("id")
    Column& references(const std::string& table, const std::string& column = "id");
    Column& on(const std::string& column);  // referenced column badlo
    Column& onDelete(const std::string& action);   // CASCADE / SET NULL / RESTRICT

    // ---- padho ----
    const std::string& name() const { return name_; }
    const std::string& type() const { return type_; }
    bool isNullable() const { return nullable_; }
    bool hasDefault() const { return hasDefault_; }
    const Value& defaultValue() const { return default_; }
    bool isUnique() const { return unique_; }
    bool isPrimary() const { return primary_; }
    bool isIndexed() const { return index_; }
    bool isAutoIncrement() const { return autoIncrement_; }
    const std::string& foreignTable() const { return refTable_; }
    const std::string& foreignColumn() const { return refColumn_; }
    const std::string& onDeleteAction() const { return onDelete_; }

    // "name" INTEGER NOT NULL DEFAULT 0 UNIQUE ...
    std::string definition() const;
    // wahi par UNIQUE ke bina — ALTER TABLE ADD COLUMN me UNIQUE nahi chalta
    // (SQLite "Cannot add a UNIQUE column" deta hai), wo alag CREATE UNIQUE
    // INDEX se aata hai.
    std::string addColumnDefinition() const;

private:
    std::string definitionImpl(bool withUnique) const;

    Dialect dialect_;
    std::string name_;
    std::string type_;
    bool nullable_ = true;
    bool hasDefault_ = false;
    Value default_;
    bool unique_ = false;
    bool primary_ = false;
    bool index_ = false;
    bool autoIncrement_ = false;
    std::string refTable_;
    std::string refColumn_;
    std::string onDelete_;
};

// ------------------------------------------------------------
//  Table — blueprint (create ke liye, ya alter ke liye)
// ------------------------------------------------------------
class Table {
public:
    explicit Table(std::string name, bool alter = false, const Dialect& dialect = Dialect());
    const Dialect& dialect() const { return dialect_; }

    const std::string& name() const { return name_; }
    bool isAlter() const { return alter_; }
    bool isIfNotExists() const { return ifNotExists_; }
    Table& ifNotExists(bool on = true);

    // ---- column types ----
    Column& increments(const std::string& name = "id");   // INTEGER PRIMARY KEY AUTOINCREMENT
    Column& id(const std::string& name = "id") { return increments(name); }
    Column& integer(const std::string& name);
    Column& bigInteger(const std::string& name);
    Column& string(const std::string& name, int length = 255);
    Column& text(const std::string& name);
    Column& boolean(const std::string& name);
    // `float` / `double` C++ keyword hain, isliye naam ye do:
    Column& floatType(const std::string& name);
    Column& doubleType(const std::string& name);
    Column& decimal(const std::string& name, int precision = 10, int scale = 2);
    Column& timestamp(const std::string& name);
    Column& datetime(const std::string& name);
    Column& json(const std::string& name);
    Column& blob(const std::string& name);
    Column& raw(const std::string& name, const std::string& type);   // apna SQL type

    // ---- table-level (sirf create me) ----
    Table& primary(const std::vector<std::string>& columns);
    Table& unique(const std::vector<std::string>& columns);
    Table& index(const std::vector<std::string>& columns);
    Table& foreign(const std::string& column, const std::string& refTable,
                   const std::string& refColumn = "id");
    // ---- alter ke liye ----
    Table& dropColumn(const std::string& name);
    Table& renameColumn(const std::string& from, const std::string& to);

    // ---- padho / SQL banao ----
    const std::vector<Column>& columns() const { return columns_; }
    const std::vector<std::string>& droppedColumns() const { return dropped_; }
    const std::vector<std::pair<std::string, std::string>>& renamedColumns() const { return renamed_; }
    std::string createSql() const;                    // CREATE TABLE ...
    std::vector<std::string> indexStatements() const; // CREATE [UNIQUE] INDEX ...
    std::vector<std::string> statements() const;      // sab kuch jo chalana hai
    std::string toSql() const;                        // statements ";\n" se jude

private:
    Column& push(std::string name, std::string type, bool autoIncrement = false);

    Dialect dialect_;
    std::string name_;
    bool alter_ = false;
    bool ifNotExists_ = false;
    std::vector<Column> columns_;
    std::vector<std::string> dropped_;
    std::vector<std::pair<std::string, std::string>> renamed_;
    std::vector<std::string> tablePrimary_;
    std::vector<std::vector<std::string>> tableUnique_;
    std::vector<std::vector<std::string>> tableIndex_;
    struct Foreign { std::string column; std::string refTable; std::string refColumn; };
    std::vector<Foreign> tableForeign_;
};

// ------------------------------------------------------------
//  Schema — sab static (Laravel ke Schema facade jaisa)
// ------------------------------------------------------------
class Schema {
public:
    using Blueprint = std::function<void(Table&)>;

    static void create(Connection& conn, const std::string& table, const Blueprint& blueprint);
    static void table(Connection& conn, const std::string& table, const Blueprint& blueprint);
    static void drop(Connection& conn, const std::string& table);
    static void dropIfExists(Connection& conn, const std::string& table);
    static bool hasTable(Connection& conn, const std::string& table);
    static void rename(Connection& conn, const std::string& from, const std::string& to);
    static bool hasColumn(Connection& conn, const std::string& table, const std::string& column);
    static std::vector<std::string> tables(Connection& conn);
    static std::vector<std::string> columns(Connection& conn, const std::string& table);

    // SQL bina chalaye banao (tests / debug)
    static std::string createSql(const Table& table) { return table.createSql(); }

    // Bina connection SQL banao — dialect dekar (tests / debug / dry-run).
    // createStatements: CREATE TABLE + CREATE INDEX...
    // alterStatements : ALTER TABLE ADD/RENAME/DROP COLUMN + CREATE INDEX...
    static std::vector<std::string> createStatements(const Dialect& dialect,
                                                     const std::string& table,
                                                     const Blueprint& blueprint);
    static std::vector<std::string> alterStatements(const Dialect& dialect,
                                                    const std::string& table,
                                                    const Blueprint& blueprint);
    static std::vector<std::string> createStatements(Connection& conn, const std::string& table,
                                                     const Blueprint& blueprint)
    {
        return createStatements(conn.dialect(), table, blueprint);
    }
    static std::vector<std::string> alterStatements(Connection& conn, const std::string& table,
                                                    const Blueprint& blueprint)
    {
        return alterStatements(conn.dialect(), table, blueprint);
    }

    // identifier check — galat naam par nova::DbError
    static void validateIdentifier(const std::string& name, const char* what);
    // Value -> SQL literal (DEFAULT ke liye): 42, 3.5, 'Ram', NULL
    static std::string literal(const Value& value);
};

} // namespace nova
