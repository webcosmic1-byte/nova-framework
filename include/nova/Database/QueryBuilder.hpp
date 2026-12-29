#pragma once

// ============================================================
//  nova::QueryBuilder — Laravel jaisa SQL builder (SQLite/koi bhi driver)
//
//      nova::Connection db;
//      db.open(":memory:");
//      db.exec("CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT, age INTEGER)");
//
//      // Connection se banao (execute bhi ho jayega)
//      auto rs = db.table("users")
//                  .select("id", "name")
//                  .where("age", ">=", 18)
//                  .orderBy("name", nova::QueryBuilder::Order::Asc)
//                  .limit(10)
//                  .get();
//
//      // insert -> last insert id
//      long long id = db.table("users")
//                       .insert(nova::QueryRow{{"name", "Ram"}, {"age", 30}});
//
//      // update / delete -> affected rows
//      long long n = db.table("users").where("id", 1)
//                      .update(nova::QueryRow{{"name", "Sita"}});
//      long long d = db.table("users").where("age", "<", 18).remove();
//
//  Do baat yaad rakho:
//    1) Value KABHI SQL string me nahi jaati — hamesha `?` bind hota hai.
//       `where("name", "x'); DROP TABLE users; --")` bhi sirf data hai.
//    2) toSql() / bindings() bina DB chalaye batate hain kya chalega
//       (standalone build mode: QueryBuilder qb; qb.table("t").where(...)).
//
//  Identifiers (table/column) aur operators pehle se check hote hain —
//  galat naam (jaise "name; DROP TABLE x") par nova::DbError aata hai.
//
//  `delete` C++ ka keyword hai, isliye delete ke liye remove() (ya
//  deleteRows()) use karte hain.
// ============================================================

#include <cstddef>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include <nova/Database/DbError.hpp>
#include <nova/Database/ResultSet.hpp>
#include <nova/Database/Value.hpp>

namespace nova {

class Connection;

// Ek row: (column, value) pairs — order wahi rehta hai jo diya gaya.
using QueryRow = std::vector<std::pair<std::string, Value>>;

class QueryBuilder {
public:
    // ORDER BY ki direction (orderBy("name", Order::Desc) ya "desc")
    enum class Order { Asc, Desc };

    // Bound builder: get()/insert()/update()/remove() connection par chalte hain.
    explicit QueryBuilder(Connection& connection);
    // Standalone: sirf SQL banata hai (toSql()/bindings()); execute karne par DbError.
    explicit QueryBuilder(Connection* connection = nullptr);

    QueryBuilder(const QueryBuilder&) = default;
    QueryBuilder& operator=(const QueryBuilder&) = default;

    // ---- FROM ----
    QueryBuilder& table(const std::string& name);
    QueryBuilder& from(const std::string& name) { return table(name); }

    // ---- SELECT list ----
    QueryBuilder& select(std::initializer_list<std::string> columns);
    template <typename... Args>
    QueryBuilder& select(const std::string& first, const Args&... rest)
    {
        // initializer_list wale overload se jaata hai -> identifier check hota hai
        return select(std::initializer_list<std::string>{first, std::string(rest)...});
    }
    QueryBuilder& distinct(bool on = true);

    // ---- WHERE ----
    // where("age", ">=", 18) — op allowed: = != <> < > <= >= LIKE NOT LIKE
    QueryBuilder& where(const std::string& column, const std::string& op, const Value& value);
    // where("name", "Ram") — op "="
    QueryBuilder& where(const std::string& column, const Value& value);
    QueryBuilder& orWhere(const std::string& column, const std::string& op, const Value& value);
    QueryBuilder& orWhere(const std::string& column, const Value& value);

    QueryBuilder& whereIn(const std::string& column, const std::vector<Value>& values);
    QueryBuilder& whereNotIn(const std::string& column, const std::vector<Value>& values);
    QueryBuilder& orWhereIn(const std::string& column, const std::vector<Value>& values);
    QueryBuilder& whereNull(const std::string& column);
    QueryBuilder& whereNotNull(const std::string& column);
    QueryBuilder& orWhereNull(const std::string& column);
    // whereRaw("age > ? OR score > ?", {18, 90.0}) — parens me band hota hai
    QueryBuilder& whereRaw(const std::string& sql, const std::vector<Value>& params = {});
    QueryBuilder& orWhereRaw(const std::string& sql, const std::vector<Value>& params = {});

    // ---- JOIN ----
    QueryBuilder& join(const std::string& table, const std::string& left, const std::string& op,
                       const std::string& right);
    QueryBuilder& leftJoin(const std::string& table, const std::string& left, const std::string& op,
                           const std::string& right);
    QueryBuilder& innerJoin(const std::string& table, const std::string& left, const std::string& op,
                            const std::string& right)
    {
        return join(table, left, op, right);
    }

    // ---- GROUP BY / HAVING / ORDER BY / LIMIT ----
    QueryBuilder& groupBy(const std::string& column);
    QueryBuilder& groupBy(std::initializer_list<std::string> columns);
    QueryBuilder& having(const std::string& column, const std::string& op, const Value& value);
    QueryBuilder& having(const std::string& column, const Value& value);
    QueryBuilder& havingRaw(const std::string& sql, const std::vector<Value>& params = {});
    QueryBuilder& orderBy(const std::string& column, Order order = Order::Asc);
    QueryBuilder& orderBy(const std::string& column, const std::string& direction);   // "asc"/"desc"
    QueryBuilder& orderByDesc(const std::string& column) { return orderBy(column, Order::Desc); }
    QueryBuilder& limit(std::size_t rows);
    QueryBuilder& offset(std::size_t rows);

    // ---- statement build (bina chalaye) ----
    QueryBuilder& setInsert(const QueryRow& row);
    QueryBuilder& setInsertRows(const std::vector<QueryRow>& rows);
    QueryBuilder& setValues(const QueryRow& values);   // UPDATE ke liye
    QueryBuilder& setDelete();                          // DELETE ke liye
    QueryBuilder& raw(const std::string& sql, const std::vector<Value>& params = {});

    // ---- SQL + bindings (DB ke bina testable) ----
    std::string toSql() const;
    std::vector<Value> bindings() const;

    // ---- execute ----
    ResultSet get();            // SELECT -> ResultSet
    ResultSet first();          // SELECT ... LIMIT 1
    long long insert(const QueryRow& row);                     // -> last insert id
    long long insertRows(const std::vector<QueryRow>& rows);   // -> affected rows
    long long update(const QueryRow& values);                  // -> affected rows
    long long remove();                                        // -> affected rows
    long long deleteRows() { return remove(); }
    long long count();          // SELECT COUNT(*) (GROUP BY ho to rows ki ginti)
    bool exists();

private:
    enum class Mode { Select, Insert, Update, Delete, Raw };

    Connection* requireConn() const;

    std::string buildSelect(const std::string& columns, bool forceLimitOne, bool includeOrder,
                            std::vector<Value>& binds) const;
    std::string buildInsert(std::vector<Value>& binds) const;
    std::string buildUpdate(std::vector<Value>& binds) const;
    std::string buildDelete(std::vector<Value>& binds) const;
    std::string buildCurrent(std::vector<Value>& binds) const;

    void appendWheres(std::string& sql, std::vector<Value>& binds) const;
    void appendHavings(std::string& sql, std::vector<Value>& binds) const;
    long long runWrite(const std::string& sql, const std::vector<Value>& binds, bool wantInsertId);

    struct Condition {
        std::string sql;
        std::vector<Value> params;
        bool isOr = false;
    };
    struct JoinClause {
        std::string type;      // "INNER" / "LEFT"
        std::string table;
        std::string left;
        std::string op;
        std::string right;
    };

    Connection* conn_ = nullptr;
    Mode mode_ = Mode::Select;
    std::string table_;
    std::vector<std::string> columns_;
    bool distinct_ = false;
    std::vector<JoinClause> joins_;
    std::vector<Condition> wheres_;
    std::vector<std::string> groups_;
    std::vector<Condition> havings_;
    std::vector<std::string> orders_;
    long long limit_ = -1;
    long long offset_ = -1;
    std::vector<QueryRow> insertRows_;
    QueryRow updateValues_;
    std::string rawSql_;
    std::vector<Value> rawParams_;
};

} // namespace nova
