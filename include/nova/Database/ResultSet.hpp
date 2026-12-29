#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <nova/Database/Value.hpp>

namespace nova {

// ============================================================
//  nova::ResultSet — SELECT ka result (columns + rows)
//
//      auto rs = conn.query("SELECT id, name FROM users WHERE age > ?", {18});
//      rs.rowCount();            // 2
//      rs.columnCount();         // 2
//      rs.columnNames();         // {"id", "name"}
//
//      rs.row(0).getInt("id");           // naam se
//      rs.row(0).getInt(0);              // index se
//      rs.row(0).getString("name");      // "Ram"
//      rs.row(0).isNull("name");         // false
//      rs[1].getDouble("score");         // operator[] bhi row deta hai
//
//  Row ek halka view hai (ResultSet ke andar ka data) — ResultSet jeena
//  chahiye jab tak Row use ho raha hai.
//
//  Galat column index / naam -> nova::DbError.
// ============================================================
class ResultSet {
public:
    class Row {
    public:
        Row(const ResultSet* set, std::size_t index) : set_(set), index_(index) {}

        std::size_t size() const;
        const Value& get(std::size_t column) const;
        const Value& get(const std::string& column) const;

        std::string getString(std::size_t column) const { return get(column).toText(); }
        std::string getString(const std::string& column) const { return get(column).toText(); }
        long long getInt(std::size_t column) const { return get(column).toInt(); }
        long long getInt(const std::string& column) const { return get(column).toInt(); }
        double getDouble(std::size_t column) const { return get(column).toDouble(); }
        double getDouble(const std::string& column) const { return get(column).toDouble(); }
        bool isNull(std::size_t column) const { return get(column).isNull(); }
        bool isNull(const std::string& column) const { return get(column).isNull(); }

        const std::vector<Value>& values() const;

    private:
        const ResultSet* set_;
        std::size_t index_;
    };

    ResultSet() = default;
    ResultSet(std::vector<std::string> columns, std::vector<std::vector<Value>> rows);

    std::size_t rowCount() const { return rows_.size(); }
    std::size_t columnCount() const { return columns_.size(); }
    bool empty() const { return rows_.empty(); }

    const std::vector<std::string>& columnNames() const { return columns_; }
    const std::string& columnName(std::size_t column) const;
    bool hasColumn(const std::string& name) const;
    int columnIndex(const std::string& name) const;   // -1 = nahi mila

    const std::vector<Value>& values(std::size_t row) const;
    Row row(std::size_t index) const { return Row(this, index); }
    Row operator[](std::size_t index) const { return Row(this, index); }

    void clear();

private:
    std::vector<std::string> columns_;
    std::vector<std::vector<Value>> rows_;
};

} // namespace nova
