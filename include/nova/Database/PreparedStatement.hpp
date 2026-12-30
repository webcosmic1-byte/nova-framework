#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <nova/Database/Driver.hpp>
#include <nova/Database/QueryLog.hpp>
#include <nova/Database/ResultSet.hpp>
#include <nova/Database/Value.hpp>

namespace nova {

// ============================================================
//  nova::PreparedStatement — ? params ke saath ek tayyar statement
//
//  SQL me value seedha nahi jodte, ? me bind karte hain (SQL injection
//  isliye rukta hai — value hamesha data hi rehti hai):
//
//      auto st = conn.prepare("INSERT INTO users (name, age) VALUES (?, ?)");
//      st.bind(1, "Ram").bind(2, 30);
//      st.execute();                        // DML -> affected rows
//
//      auto st2 = conn.prepare("SELECT name FROM users WHERE age > ?");
//      auto rs = st2.query({18});           // params saath me
//
//  Bind 1-based hai (1st ?, 2nd ?, ...). reset() statement ko shuru me
//  le jaata hai aur bindings saaf kar deta hai, isliye ek hi statement
//  loop me baar-baar chalti hai.
//
//  query()/execute() QueryLog me entry likhte hain; step() se row-by-row
//  padhna logging ke bahar hai (bade result ke liye).
// ============================================================
class PreparedStatement {
public:
    PreparedStatement(std::unique_ptr<Statement> statement, std::string sql, std::shared_ptr<QueryLog> log);
    ~PreparedStatement() = default;

    PreparedStatement(const PreparedStatement&) = delete;
    PreparedStatement& operator=(const PreparedStatement&) = delete;
    PreparedStatement(PreparedStatement&&) noexcept = default;
    PreparedStatement& operator=(PreparedStatement&&) noexcept = default;

    const std::string& sql() const { return sql_; }
    std::size_t parameterCount() const;
    std::size_t columnCount() const;
    std::vector<std::string> columnNames() const;

    // 1-based bind, chaining ke liye *this
    PreparedStatement& bind(std::size_t index, const Value& value);
    PreparedStatement& bindAll(const std::vector<Value>& params);

    // Ek row aage (manual iteration). true = row mili.
    bool step();

    // step() ke baad current row ki value (0-based column)
    const Value& value(std::size_t column) const;
    std::string getString(std::size_t column) const;
    long long getInt(std::size_t column) const;
    double getDouble(std::size_t column) const;
    bool isNull(std::size_t column) const;

    void reset();

    // DML: chalao aur affected rows lauta do (log bhi hota hai)
    long long execute();

    // SELECT: params bind karo, saari rows lauta do (log bhi hota hai).
    // params khaali ho to pehle se bind ki hui values hi use hoti hain.
    ResultSet query(const std::vector<Value>& params = {});

private:
    void logRun(double ms, long long rows, bool ok, const std::string& error, const std::vector<Value>& params);
    // parameter wale statement ko bina binding ke chalane se rokta hai
    void requireBindings() const;

    std::unique_ptr<Statement> statement_;
    std::string sql_;
    std::shared_ptr<QueryLog> log_;
    std::vector<Value> bound_;
    bool used_ = false;
};

} // namespace nova
