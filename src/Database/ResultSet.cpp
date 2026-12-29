// ============================================================
//  nova::ResultSet — implementation
// ============================================================

#include <nova/Database/DbError.hpp>
#include <nova/Database/ResultSet.hpp>

namespace nova {

ResultSet::ResultSet(std::vector<std::string> columns, std::vector<std::vector<Value>> rows)
    : columns_(std::move(columns)), rows_(std::move(rows))
{
}

const std::string& ResultSet::columnName(std::size_t column) const
{
    if (column >= columns_.size())
        throw DbError("column index out of range: " + std::to_string(column) +
                      " (columnCount " + std::to_string(columns_.size()) + ")");
    return columns_[column];
}

int ResultSet::columnIndex(const std::string& name) const
{
    for (std::size_t i = 0; i < columns_.size(); ++i) {
        if (columns_[i] == name) return static_cast<int>(i);
    }
    return -1;
}

bool ResultSet::hasColumn(const std::string& name) const { return columnIndex(name) >= 0; }

const std::vector<Value>& ResultSet::values(std::size_t row) const
{
    if (row >= rows_.size())
        throw DbError("row index out of range: " + std::to_string(row) +
                      " (rowCount " + std::to_string(rows_.size()) + ")");
    return rows_[row];
}

void ResultSet::clear()
{
    rows_.clear();
}

// ---- Row ----

std::size_t ResultSet::Row::size() const
{
    return set_ == nullptr ? 0 : set_->columnCount();
}

const Value& ResultSet::Row::get(std::size_t column) const
{
    if (set_ == nullptr) throw DbError("row is not attached to a result set");
    const std::vector<Value>& values = set_->values(index_);
    if (column >= values.size())
        throw DbError("column index out of range: " + std::to_string(column) +
                      " (columnCount " + std::to_string(values.size()) + ")");
    return values[column];
}

const Value& ResultSet::Row::get(const std::string& column) const
{
    if (set_ == nullptr) throw DbError("row is not attached to a result set");
    int index = set_->columnIndex(column);
    if (index < 0) throw DbError("column not found: " + column);
    return get(static_cast<std::size_t>(index));
}

const std::vector<Value>& ResultSet::Row::values() const
{
    if (set_ == nullptr) throw DbError("row is not attached to a result set");
    return set_->values(index_);
}

} // namespace nova
