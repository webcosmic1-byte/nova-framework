#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <utility>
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
//  Row ek halka view hai, lekin data shared ownership me hai (shared_ptr) —
//  isliye `auto r = conn.query("...").row(0);`, ResultSet ka move/copy ya
//  clear() ke baad bhi Row dangling nahi hota.
//
//  Galat column index / naam -> nova::DbError.
// ============================================================
class ResultSet {
    // Andar ka data shared_ptr me: ResultSet aur uske Row dono isi ko rakhte hain.
    struct Data {
        std::vector<std::string> columns;
        std::vector<std::vector<Value>> rows;
    };

public:
    class Row {
    public:
        Row() = default;
        Row(std::shared_ptr<const Data> data, std::size_t index)
            : data_(std::move(data)), index_(index) {}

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
        std::shared_ptr<const Data> data_;
        std::size_t index_ = 0;
    };

    ResultSet() = default;
    ResultSet(std::vector<std::string> columns, std::vector<std::vector<Value>> rows);

    std::size_t rowCount() const { return data_ ? data_->rows.size() : 0; }
    std::size_t columnCount() const { return data_ ? data_->columns.size() : 0; }
    bool empty() const { return rowCount() == 0; }

    const std::vector<std::string>& columnNames() const;
    const std::string& columnName(std::size_t column) const;
    bool hasColumn(const std::string& name) const;
    int columnIndex(const std::string& name) const;   // -1 = nahi mila

    const std::vector<Value>& values(std::size_t row) const;
    Row row(std::size_t index) const { return Row(data_, index); }
    Row operator[](std::size_t index) const { return Row(data_, index); }

    // Rows khaali karo. Pehle se banaye hue Row objects apna data rakhte hain
    // (naya khaali buffer ban jaata hai), isliye wo invalid nahi hote.
    void clear();

private:
    std::shared_ptr<Data> data_ = std::make_shared<Data>();
};

} // namespace nova
