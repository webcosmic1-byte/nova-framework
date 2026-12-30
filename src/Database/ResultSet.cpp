// ============================================================
//  nova::ResultSet — implementation
// ============================================================

#include <nova/Database/DbError.hpp>
#include <nova/Database/ResultSet.hpp>

namespace nova {

ResultSet::ResultSet(std::vector<std::string> columns, std::vector<std::vector<Value>> rows)
{
    data_->columns = std::move(columns);
    data_->rows = std::move(rows);
}

const std::vector<std::string>& ResultSet::columnNames() const { return data_->columns; }

const std::string& ResultSet::columnName(std::size_t column) const
{
    if (column >= data_->columns.size())
        throw DbError("column index out of range: " + std::to_string(column) +
                      " (columnCount " + std::to_string(data_->columns.size()) + ")");
    return data_->columns[column];
}

int ResultSet::columnIndex(const std::string& name) const
{
    for (std::size_t i = 0; i < data_->columns.size(); ++i) {
        if (data_->columns[i] == name) return static_cast<int>(i);
    }
    return -1;
}

bool ResultSet::hasColumn(const std::string& name) const { return columnIndex(name) >= 0; }

const std::vector<Value>& ResultSet::values(std::size_t row) const
{
    if (row >= data_->rows.size())
        throw DbError("row index out of range: " + std::to_string(row) +
                      " (rowCount " + std::to_string(data_->rows.size()) + ")");
    return data_->rows[row];
}

void ResultSet::clear()
{
    // Naya khaali buffer — pehle nikale hue Row apna data zinda rakhte hain.
    data_ = std::make_shared<Data>();
}

// ---- Row ----

std::size_t ResultSet::Row::size() const
{
    return data_ == nullptr ? 0 : data_->columns.size();
}

const Value& ResultSet::Row::get(std::size_t column) const
{
    if (data_ == nullptr) throw DbError("row is not attached to a result set");
    if (index_ >= data_->rows.size())
        throw DbError("row index out of range: " + std::to_string(index_) +
                      " (rowCount " + std::to_string(data_->rows.size()) + ")");
    const std::vector<Value>& values = data_->rows[index_];
    if (column >= values.size())
        throw DbError("column index out of range: " + std::to_string(column) +
                      " (columnCount " + std::to_string(values.size()) + ")");
    return values[column];
}

const Value& ResultSet::Row::get(const std::string& column) const
{
    if (data_ == nullptr) throw DbError("row is not attached to a result set");
    int index = -1;
    for (std::size_t i = 0; i < data_->columns.size(); ++i) {
        if (data_->columns[i] == column) {
            index = static_cast<int>(i);
            break;
        }
    }
    if (index < 0) throw DbError("column not found: " + column);
    return get(static_cast<std::size_t>(index));
}

const std::vector<Value>& ResultSet::Row::values() const
{
    if (data_ == nullptr) throw DbError("row is not attached to a result set");
    if (index_ >= data_->rows.size())
        throw DbError("row index out of range: " + std::to_string(index_) +
                      " (rowCount " + std::to_string(data_->rows.size()) + ")");
    return data_->rows[index_];
}

} // namespace nova
