#pragma once

#include <string>
#include <string_view>
#include <vector>

#include <nova/Xlsx/XlsxError.hpp>

namespace nova {
namespace Xlsx {

// ============================================================
//  nova::Xlsx — .xlsx (Excel) padhna / likhna
//
//  Andar se repo ka hi Zip + Xml use hota hai — koi third-party
//  library nahi. Likhne wali file Excel / LibreOffice me khulti hai
//  (minimal par valid OOXML parts).
//
//  Usage:
//      nova::Xlsx::Workbook book;
//      auto& s = book.addSheet("Sales");
//      s.setCell(0, 0, nova::Xlsx::Cell::fromString("Ram"));
//      s.setCell(0, 1, nova::Xlsx::Cell::fromNumber(1200));
//      s.setCell(1, 0, nova::Xlsx::Cell::fromFormula("SUM(B1:B1)", 1200));
//      book.save("sales.xlsx");
//
//      nova::Xlsx::Workbook back = nova::Xlsx::Workbook::loadFile("sales.xlsx");
//      back.sheet("Sales").getCell(0, 1).toString();   // "1200"
//
//  Cell types: Empty, String, Number, Bool, Formula (cached value ke saath).
//  Row/column index 0-based hai (Excel ki tarah 1-based nahi).
// ============================================================

class Cell {
public:
    enum class Type { Empty, String, Number, Bool, Formula };

    Type type = Type::Empty;
    std::string value;      // String: text; Formula: expression (bina '=')
    double numeric = 0.0;   // Number ki value; Formula ka cached result
    bool boolean = false;

    Cell() = default;
    Cell(Type cellType, const std::string& text, double number, bool flag)
        : type(cellType), value(text), numeric(number), boolean(flag)
    {
    }

    static Cell fromString(const std::string& text);
    static Cell fromNumber(double number);
    static Cell fromBool(bool value);
    // expression bina '=' ke do (e.g. "SUM(A1:A3)"), cached = aakhri result
    static Cell fromFormula(const std::string& expression, double cached = 0.0);
    static Cell empty();

    bool isEmpty() const { return type == Type::Empty; }
    bool isNumber() const { return type == Type::Number; }
    bool isString() const { return type == Type::String; }
    bool isBool() const { return type == Type::Bool; }
    bool isFormula() const { return type == Type::Formula; }

    // insaan ke padhne layak text ("42", "Ram", "TRUE", formula ka cached value)
    std::string toString() const;
    // number kisi bhi numeric type se (String/Bool/Formula ho to 0)
    double toNumber() const;
};

class Sheet {
public:
    std::string name;
    std::vector<std::vector<Cell>> rows;   // rows[row][column]

    Sheet() = default;
    explicit Sheet(const std::string& sheetName) : name(sheetName) {}

    int rowCount() const { return static_cast<int>(rows.size()); }
    int columnCount() const;   // sabse lambi row ki lambai

    // 0-based; grid apne aap bada ho jata hai
    void setCell(int row, int column, const Cell& cell);
    Cell getCell(int row, int column) const;   // bahar ho to empty Cell
    void appendRow(const std::vector<Cell>& cells);
    void appendRow(const std::vector<std::string>& values);
    void clear() { rows.clear(); }

    // CSV <-> Sheet (nova::Csv ke upar)
    static Sheet fromCsv(const std::string& csv, const std::string& sheetName = "Sheet1");
    std::string toCsv() const;

    // 0 -> "A", 25 -> "Z", 26 -> "AA"
    static std::string columnName(int index);
    // "A" -> 0, "AA" -> 26; galat ho to -1
    static int columnIndex(std::string_view name);
};

class Workbook {
public:
    Workbook() = default;

    // ---- sheets ----
    Sheet& addSheet(const std::string& name);          // naya sheet
    Sheet& sheet(const std::string& name);             // mila nahi to XlsxError
    const Sheet& sheet(const std::string& name) const;
    Sheet& sheetAt(int index);
    int sheetIndex(const std::string& name) const;     // -1 = nahi hai
    bool hasSheet(const std::string& name) const { return sheetIndex(name) >= 0; }
    int sheetCount() const { return static_cast<int>(sheets_.size()); }
    std::vector<Sheet>& sheets() { return sheets_; }
    const std::vector<Sheet>& sheets() const { return sheets_; }

    // ---- cell helpers (sheet ke naam se) ----
    void setCell(const std::string& sheetName, int row, int column, const Cell& cell);
    Cell getCell(const std::string& sheetName, int row, int column) const;

    // ---- save / load ----
    std::string bytes() const;
    bool save(const std::string& path) const;
    static Workbook load(const std::string& bytes);
    static Workbook loadFile(const std::string& path);

private:
    std::vector<Sheet> sheets_;
};

} // namespace Xlsx
} // namespace nova
