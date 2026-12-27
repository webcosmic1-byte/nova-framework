#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nova {

// ============================================================
//  nova::Sql — basic SQL parser (query builder helpers ke liye)
//
//  Usage:
//      auto q = nova::Sql::parseSelect(
//          "SELECT id, name AS n FROM users WHERE age > 18 AND city = 'Delhi' ORDER BY id DESC LIMIT 10");
//      q.columns[0].name;     // "id"
//      q.columns[1].alias;    // "n"
//      q.table;               // "users"
//      q.where[0].column;     // "age"
//      q.where[0].op;         // ">"
//      q.where[0].value;      // "18"
//      q.orderBy;             // "id"
//      q.descending;          // true
//      q.limit;               // 10
//
//      auto ins = nova::Sql::parseInsert("INSERT INTO users (name, age) VALUES ('Ram', 20)");
//      auto upd = nova::Sql::parseUpdate("UPDATE users SET name = 'Sita' WHERE id = 1");
//      auto del = nova::Sql::parseDelete("DELETE FROM users WHERE id = 1");
//
//      nova::Sql::quote("user name");   // "`user name`"   (identifier safe)
//      nova::Sql::escape("O'Brien");    // "O''Brien"      (string literal safe)
//
//  Galat SQL -> nova::FormatError.
// ============================================================
class Sql {
public:
    struct Column {
        std::string name;
        std::string alias;
    };

    struct Condition {
        std::string column;
        std::string op;      // "=", "!=", "<>", "<", ">", "<=", ">=", "LIKE"
        std::string value;   // text ke bina quotes (number/string/NULL)
    };

    struct Select {
        std::vector<Column> columns;        // "*" = star
        std::string table;
        std::vector<Condition> where;       // AND se jude
        std::string orderBy;
        bool descending = false;
        long long limit = -1;               // -1 = nahi diya
        long long offset = -1;
    };

    struct Insert {
        std::string table;
        std::vector<std::string> columns;
        std::vector<std::vector<std::string>> values;   // har row ek vector
    };

    struct Update {
        std::string table;
        std::vector<std::pair<std::string, std::string>> assignments;
        std::vector<Condition> where;
    };

    struct Delete {
        std::string table;
        std::vector<Condition> where;
    };

    static std::vector<std::string> tokenize(std::string_view sql);

    static Select parseSelect(std::string_view sql);
    static Insert parseInsert(std::string_view sql);
    static Update parseUpdate(std::string_view sql);
    static Delete parseDelete(std::string_view sql);

    static std::string quote(std::string_view identifier);
    static std::string escape(std::string_view value);
};

} // namespace nova
