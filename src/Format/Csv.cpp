// ============================================================
//  nova::Csv — implementation
// ============================================================

#include <nova/Format/Csv.hpp>
#include <nova/Format/FormatError.hpp>

namespace nova {

namespace {

// koi row jisme waqai data ho (sirf khaali rows wali file me trailing khaali line bhi row hai)
bool hasContentRow(const std::vector<std::vector<std::string>>& rows)
{
    for (const auto& r : rows) {
        if (!(r.size() == 1 && r[0].empty())) return true;
    }
    return false;
}


std::string escapeFieldImpl(std::string_view field, char delimiter)
{
    bool needQuotes = false;
    for (char ch : field) {
        if (ch == delimiter || ch == '"' || ch == '\n' || ch == '\r') {
            needQuotes = true;
            break;
        }
    }
    if (!needQuotes) return std::string(field);

    std::string out;
    out.reserve(field.size() + 2);
    out += '"';
    for (char ch : field) {
        if (ch == '"') out += '"';   // "" escape
        out += ch;
    }
    out += '"';
    return out;
}

} // namespace

std::string Csv::escapeField(std::string_view field, char delimiter)
{
    return escapeFieldImpl(field, delimiter);
}

Csv::Rows Csv::parse(std::string_view text, char delimiter)
{
    Rows rows;
    Row row;
    std::string field;
    bool fieldStarted = false;   // is row me kuch aaya (khaali row pata karne ke liye)
    bool inQuotes = false;
    std::size_t i = 0;

    while (i < text.size()) {
        const char ch = text[i];

        if (inQuotes) {
            if (ch == '"') {
                if (i + 1 < text.size() && text[i + 1] == '"') {
                    field += '"';
                    i += 2;
                    continue;
                }
                inQuotes = false;
                ++i;
                continue;
            }
            field += ch;
            ++i;
            continue;
        }

        if (ch == '"' && field.empty()) {
            inQuotes = true;
            fieldStarted = true;
            ++i;
            continue;
        }

        if (ch == delimiter) {
            row.push_back(std::move(field));
            field.clear();
            fieldStarted = true;
            ++i;
            continue;
        }

        if (ch == '\n' || ch == '\r') {
            // row khatam (CRLF ko ek newline samjho)
            if (ch == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
            if (fieldStarted || !field.empty() || !row.empty()) {
                row.push_back(std::move(field));
                rows.push_back(std::move(row));
                row.clear();
                field.clear();
                fieldStarted = false;
            } else {
                // khaali line = ek khaali field wali row
                row.push_back(std::string());
                rows.push_back(std::move(row));
                row.clear();
            }
            ++i;
            continue;
        }

        field += ch;
        fieldStarted = true;
        ++i;
    }

    if (inQuotes) throw FormatError("Csv::parse: quote band nahi hua");

    if (fieldStarted || !field.empty() || !row.empty()) {
        row.push_back(std::move(field));
        rows.push_back(std::move(row));
    }

    // file ke aakhir wali saari khaali lines ek hi baar me hata do (RFC 4180 me empty
    // record nahi hota). Pehle sirf aakhri line dekhi jati thi, isliye "a,b\n\n" me 1 row
    // aur "a,b\n\n\n" me 3 rows aate the. Poori file khaali rows ki ho (write({{""}}) == "\n")
    // to kuch nahi hatate, warna round-trip tootta hai.
    while (rows.size() > 1 && rows.back().size() == 1 && rows.back()[0].empty() && hasContentRow(rows)) {
        rows.pop_back();
    }

    return rows;
}

Csv::Table Csv::parseWithHeaders(std::string_view text, char delimiter)
{
    Table table;
    Rows rows = parse(text, delimiter);
    if (rows.empty()) return table;

    table.headers = std::move(rows.front());
    rows.erase(rows.begin());
    table.rows = std::move(rows);
    return table;
}

std::string Csv::write(const Rows& rows, char delimiter)
{
    std::string out;
    for (const auto& row : rows) {
        for (std::size_t i = 0; i < row.size(); ++i) {
            if (i > 0) out += delimiter;
            out += escapeFieldImpl(row[i], delimiter);
        }
        out += '\n';
    }
    return out;
}

std::string Csv::write(const Table& table, char delimiter)
{
    Rows rows;
    rows.reserve(table.rows.size() + 1);
    if (!table.headers.empty()) rows.push_back(table.headers);
    for (const auto& row : table.rows) rows.push_back(row);
    return write(rows, delimiter);
}

Json Csv::toJson(std::string_view text, char delimiter)
{
    const Table table = parseWithHeaders(text, delimiter);

    Json array = Json::array();
    for (const auto& row : table.rows) {
        Json object = Json::object();
        for (std::size_t i = 0; i < table.headers.size(); ++i) {
            object[table.headers[i]] = (i < row.size()) ? Json(row[i]) : Json("");
        }
        array.pushBack(object);
    }
    return array;
}

std::string Csv::fromJson(const Json& data, char delimiter)
{
    if (!data.isArray()) throw FormatError("Csv::fromJson: array chahiye");

    Rows rows;

    // array of objects? (pehla element object ho)
    if (data.size() > 0 && data[0].isObject()) {
        std::vector<std::string> headers;
        for (std::size_t i = 0; i < data.size(); ++i) {
            for (const auto& key : data[i].keys()) {
                bool found = false;
                for (const auto& h : headers) {
                    if (h == key) { found = true; break; }
                }
                if (!found) headers.push_back(key);
            }
        }
        rows.push_back(headers);

        for (std::size_t i = 0; i < data.size(); ++i) {
            Row row;
            for (const auto& h : headers) {
                const Json cell = data[i][h];
                if (cell.isNull()) row.push_back("");
                else if (cell.isString()) row.push_back(cell.asString());
                else row.push_back(cell.dump());
            }
            rows.push_back(std::move(row));
        }
        return write(rows, delimiter);
    }

    // array of arrays
    for (std::size_t i = 0; i < data.size(); ++i) {
        const Json& item = data[i];
        if (!item.isArray()) throw FormatError("Csv::fromJson: array of objects ya array of arrays chahiye");
        Row row;
        for (std::size_t k = 0; k < item.size(); ++k) {
            const Json& cell = item[k];
            if (cell.isNull()) row.push_back("");
            else if (cell.isString()) row.push_back(cell.asString());
            else row.push_back(cell.dump());
        }
        rows.push_back(std::move(row));
    }
    return write(rows, delimiter);
}

} // namespace nova
