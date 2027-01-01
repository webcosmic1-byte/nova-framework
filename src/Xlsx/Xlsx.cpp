// ============================================================
//  nova::Xlsx — Cell / Sheet / Workbook ka core (CSV helpers bhi)
// ============================================================

#include <nova/Xlsx/Xlsx.hpp>

#include <nova/Format/Csv.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace nova {
namespace Xlsx {

// ------------------------------------------------------------
//  Cell
// ------------------------------------------------------------

Cell Cell::fromString(const std::string& text) { return Cell(Type::String, text, 0.0, false); }

Cell Cell::fromNumber(double number) { return Cell(Type::Number, std::string(), number, false); }

Cell Cell::fromBool(bool value) { return Cell(Type::Bool, std::string(), 0.0, value); }

Cell Cell::fromFormula(const std::string& expression, double cached)
{
    std::string expr = expression;
    if (!expr.empty() && expr[0] == '=') expr.erase(0, 1);   // '=' optional hai
    return Cell(Type::Formula, expr, cached, false);
}

Cell Cell::empty() { return Cell(); }

std::string Cell::toString() const
{
    switch (type) {
    case Type::Empty: return std::string();
    case Type::String: return value;
    case Type::Bool: return boolean ? "TRUE" : "FALSE";
    case Type::Formula: {
        // formula ka cached result hi dikhate hain
        char buffer[64];
        std::snprintf(buffer, sizeof buffer, "%.15g", numeric);
        return std::string(buffer);
    }
    case Type::Number: {
        char buffer[64];
        std::snprintf(buffer, sizeof buffer, "%.15g", numeric);
        return std::string(buffer);
    }
    }
    return std::string();
}

double Cell::toNumber() const
{
    if (type == Type::Number || type == Type::Formula) return numeric;
    return 0.0;
}

// ------------------------------------------------------------
//  Sheet
// ------------------------------------------------------------

int Sheet::columnCount() const
{
    std::size_t widest = 0;
    for (std::size_t r = 0; r < rows.size(); ++r) {
        if (rows[r].size() > widest) widest = rows[r].size();
    }
    return static_cast<int>(widest);
}

void Sheet::setCell(int row, int column, const Cell& cell)
{
    if (row < 0 || column < 0) throw XlsxError("Sheet::setCell: row/column negative nahi ho sakta");
    if (rows.size() <= static_cast<std::size_t>(row)) rows.resize(static_cast<std::size_t>(row) + 1);
    if (rows[static_cast<std::size_t>(row)].size() <= static_cast<std::size_t>(column)) {
        rows[static_cast<std::size_t>(row)].resize(static_cast<std::size_t>(column) + 1);
    }
    rows[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)] = cell;
}

Cell Sheet::getCell(int row, int column) const
{
    if (row < 0 || column < 0) return Cell();
    if (static_cast<std::size_t>(row) >= rows.size()) return Cell();
    const std::vector<Cell>& line = rows[static_cast<std::size_t>(row)];
    if (static_cast<std::size_t>(column) >= line.size()) return Cell();
    return line[static_cast<std::size_t>(column)];
}

void Sheet::appendRow(const std::vector<Cell>& cells) { rows.push_back(cells); }

void Sheet::appendRow(const std::vector<std::string>& values)
{
    std::vector<Cell> line;
    line.reserve(values.size());
    for (std::size_t i = 0; i < values.size(); ++i) line.push_back(Cell::fromString(values[i]));
    rows.push_back(line);
}

std::string Sheet::columnName(int index)
{
    if (index < 0) return std::string();
    std::string out;
    int value = index;
    while (true) {
        out += static_cast<char>('A' + (value % 26));
        value = value / 26 - 1;
        if (value < 0) break;
    }
    // ulta aa gaya hai, palat do
    std::string reversed;
    for (std::size_t i = out.size(); i > 0; --i) reversed += out[i - 1];
    return reversed;
}

int Sheet::columnIndex(std::string_view name)
{
    if (name.empty()) return -1;
    int value = 0;
    for (std::size_t i = 0; i < name.size(); ++i) {
        char c = name[i];
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        if (c < 'A' || c > 'Z') return -1;
        value = value * 26 + (c - 'A' + 1);
        if (value > 16384) return -1;   // Excel ki max column limit
    }
    return value - 1;
}

Sheet Sheet::fromCsv(const std::string& csv, const std::string& sheetName)
{
    Sheet sheet(sheetName);
    const std::vector<std::vector<std::string>> parsed = Csv::parse(csv);
    for (std::size_t r = 0; r < parsed.size(); ++r) {
        std::vector<Cell> line;
        line.reserve(parsed[r].size());
        for (std::size_t c = 0; c < parsed[r].size(); ++c) line.push_back(Cell::fromString(parsed[r][c]));
        sheet.rows.push_back(line);
    }
    return sheet;
}

std::string Sheet::toCsv() const
{
    std::vector<std::vector<std::string>> out;
    out.reserve(rows.size());
    for (std::size_t r = 0; r < rows.size(); ++r) {
        std::vector<std::string> line;
        line.reserve(rows[r].size());
        for (std::size_t c = 0; c < rows[r].size(); ++c) line.push_back(rows[r][c].toString());
        out.push_back(line);
    }
    return Csv::write(out);
}

// ------------------------------------------------------------
//  Workbook
// ------------------------------------------------------------

Sheet& Workbook::addSheet(const std::string& name)
{
    if (name.empty()) throw XlsxError("Workbook::addSheet: sheet ka naam khali nahi ho sakta");
    if (hasSheet(name)) throw XlsxError("Workbook::addSheet: sheet pehle se hai: " + name);
    sheets_.push_back(Sheet(name));
    return sheets_.back();
}

int Workbook::sheetIndex(const std::string& name) const
{
    for (std::size_t i = 0; i < sheets_.size(); ++i) {
        if (sheets_[i].name == name) return static_cast<int>(i);
    }
    return -1;
}

Sheet& Workbook::sheet(const std::string& name)
{
    const int index = sheetIndex(name);
    if (index < 0) throw XlsxError("Workbook::sheet: aisa sheet nahi hai: " + name);
    return sheets_[static_cast<std::size_t>(index)];
}

const Sheet& Workbook::sheet(const std::string& name) const
{
    const int index = sheetIndex(name);
    if (index < 0) throw XlsxError("Workbook::sheet: aisa sheet nahi hai: " + name);
    return sheets_[static_cast<std::size_t>(index)];
}

Sheet& Workbook::sheetAt(int index)
{
    if (index < 0 || index >= static_cast<int>(sheets_.size())) {
        throw XlsxError("Workbook::sheetAt: index galat hai: " + std::to_string(index));
    }
    return sheets_[static_cast<std::size_t>(index)];
}

void Workbook::setCell(const std::string& sheetName, int row, int column, const Cell& cell)
{
    sheet(sheetName).setCell(row, column, cell);
}

Cell Workbook::getCell(const std::string& sheetName, int row, int column) const
{
    return sheet(sheetName).getCell(row, column);
}

} // namespace Xlsx
} // namespace nova
