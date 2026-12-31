// ============================================================
//  src/Ai/Dataset.cpp — CSV / JSONL se rows, batching, split
// ============================================================

#include <nova/Ai/Dataset.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include <nova/Format/Csv.hpp>
#include <nova/Random.hpp>

namespace nova {
namespace Ai {

namespace {

std::string readWholeFile(const std::string& path, const char* who)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) throw AiError(std::string(who) + ": file khuli nahi: " + path);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

} // namespace

void Dataset::registerColumns(const Row& row)
{
    for (const auto& kv : row) {
        if (std::find(columns_.begin(), columns_.end(), kv.first) == columns_.end()) {
            columns_.push_back(kv.first);
        }
    }
}

void Dataset::addRow(Row row)
{
    registerColumns(row);
    rows_.push_back(std::move(row));
}

const Dataset::Row& Dataset::row(std::size_t index) const
{
    if (index >= rows_.size()) {
        throw AiError("Dataset::row: index " + std::to_string(index) + " size " +
                      std::to_string(rows_.size()) + " se bahar hai");
    }
    return rows_[index];
}

bool Dataset::hasColumn(const std::string& name) const
{
    return std::find(columns_.begin(), columns_.end(), name) != columns_.end();
}

std::string Dataset::getString(std::size_t index, const std::string& column,
                               const std::string& fallback) const
{
    const Row& r = row(index);
    const auto it = r.find(column);
    if (it == r.end()) return fallback;
    if (it->second.isString()) return it->second.asString();
    if (it->second.isNull()) return fallback;
    return it->second.dump();
}

double Dataset::getDouble(std::size_t index, const std::string& column, double fallback) const
{
    const Row& r = row(index);
    const auto it = r.find(column);
    if (it == r.end() || it->second.isNull()) return fallback;
    if (it->second.isNumber()) return it->second.toDouble();
    // CSV se string aayi ho to parse kar lo
    if (it->second.isString()) {
        const std::string text = it->second.asString();
        try {
            std::size_t used = 0;
            const double value = std::stod(text, &used);
            if (used == 0) return fallback;
            return value;
        } catch (const std::exception&) {
            return fallback;
        }
    }
    return fallback;
}

// ---- loading ----

Dataset Dataset::fromCsv(const std::string& csvText, bool hasHeader, char delimiter)
{
    Dataset ds;
    if (hasHeader) {
        const nova::Csv::Table table = nova::Csv::parseWithHeaders(csvText, delimiter);
        ds.columns_ = table.headers;
        for (const nova::Csv::Row& cells : table.rows) {
            Row r;
            for (std::size_t i = 0; i < table.headers.size(); ++i) {
                r[table.headers[i]] = nova::Json(i < cells.size() ? cells[i] : std::string());
            }
            ds.rows_.push_back(std::move(r));
        }
        return ds;
    }
    // header nahi hai -> saari rows data hain, columns "column1", "column2", ...
    // (parseWithHeaders pehli row ko header maan leta, isliye plain parse use karte hain)
    const nova::Csv::Rows cells = nova::Csv::parse(csvText, delimiter);
    std::size_t width = 0;
    for (const nova::Csv::Row& row : cells) width = std::max(width, row.size());
    for (std::size_t i = 0; i < width; ++i) ds.columns_.push_back("column" + std::to_string(i + 1));
    for (const nova::Csv::Row& row : cells) {
        Row r;
        for (std::size_t i = 0; i < width; ++i) {
            r[ds.columns_[i]] = nova::Json(i < row.size() ? row[i] : std::string());
        }
        ds.rows_.push_back(std::move(r));
    }
    return ds;
}

Dataset Dataset::fromCsvFile(const std::string& path, bool hasHeader, char delimiter)
{
    return fromCsv(readWholeFile(path, "Dataset::fromCsvFile"), hasHeader, delimiter);
}

Dataset Dataset::fromJsonl(const std::string& jsonlText)
{
    Dataset ds;
    std::istringstream in(jsonlText);
    std::string line;
    std::size_t lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        // khaali line skip
        bool onlySpace = true;
        for (char c : line) {
            if (!std::isspace(static_cast<unsigned char>(c))) {
                onlySpace = false;
                break;
            }
        }
        if (onlySpace) continue;

        nova::Json obj;
        if (!nova::Json::tryParse(line, obj)) {
            throw AiError("Dataset::fromJsonl: line " + std::to_string(lineNo) + " JSON nahi hai");
        }
        if (!obj.isObject()) {
            throw AiError("Dataset::fromJsonl: line " + std::to_string(lineNo) +
                          " ek JSON object hona chahiye");
        }
        Row r;
        for (const auto& kv : obj.items()) r[kv.first] = kv.second;
        ds.addRow(std::move(r));
    }
    return ds;
}

Dataset Dataset::fromJsonlFile(const std::string& path)
{
    return fromJsonl(readWholeFile(path, "Dataset::fromJsonlFile"));
}

// ---- batching / shuffle / split ----

std::vector<Dataset::Batch> Dataset::batches(std::size_t batchSize, bool shuffleRows,
                                             std::uint64_t seed) const
{
    if (batchSize == 0) throw AiError("Dataset::batches: batchSize 0 nahi ho sakta");
    std::vector<Row> order = rows_;
    if (shuffleRows) {
        nova::Random rng(seed);
        rng.shuffle(order);
    }
    std::vector<Batch> out;
    for (std::size_t i = 0; i < order.size(); i += batchSize) {
        const std::size_t end = std::min(i + batchSize, order.size());
        out.push_back(Batch(order.begin() + static_cast<std::ptrdiff_t>(i),
                            order.begin() + static_cast<std::ptrdiff_t>(end)));
    }
    return out;
}

void Dataset::shuffle(std::uint64_t seed)
{
    nova::Random rng(seed);
    rng.shuffle(rows_);
}

void Dataset::split(double trainRatio, Dataset& train, Dataset& test, std::uint64_t seed) const
{
    if (trainRatio < 0.0 || trainRatio > 1.0) {
        throw AiError("Dataset::split: trainRatio 0..1 ke beech hona chahiye");
    }
    std::vector<Row> order = rows_;
    nova::Random rng(seed);
    rng.shuffle(order);

    const std::size_t cut =
        static_cast<std::size_t>(std::llround(trainRatio * static_cast<double>(order.size())));
    train = Dataset();
    test = Dataset();
    for (std::size_t i = 0; i < order.size(); ++i) {
        if (i < cut) {
            train.addRow(order[i]);
        } else {
            test.addRow(order[i]);
        }
    }
}

Dataset Dataset::slice(std::size_t begin, std::size_t end) const
{
    if (begin > end || end > rows_.size()) {
        throw AiError("Dataset::slice: range [" + std::to_string(begin) + ", " +
                      std::to_string(end) + ") size " + std::to_string(rows_.size()) +
                      " ke andar nahi hai");
    }
    Dataset out;
    out.columns_ = columns_;
    for (std::size_t i = begin; i < end; ++i) out.rows_.push_back(rows_[i]);
    return out;
}

void Dataset::forEach(const std::function<void(std::size_t, const Row&)>& fn) const
{
    for (std::size_t i = 0; i < rows_.size(); ++i) fn(i, rows_[i]);
}

// ---- output ----

std::string Dataset::toJsonl() const
{
    std::string out;
    for (const Row& r : rows_) {
        nova::Json obj = nova::Json::object();
        for (const auto& kv : r) obj[kv.first] = kv.second;
        out += obj.dump();
        out += '\n';
    }
    return out;
}

void Dataset::saveJsonl(const std::string& path) const
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw AiError("Dataset::saveJsonl: file likhi nahi ja saki: " + path);
    out << toJsonl();
}

} // namespace Ai
} // namespace nova
