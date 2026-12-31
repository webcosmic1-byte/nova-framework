#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include <nova/Ai/AiError.hpp>
#include <nova/Json/Json.hpp>

namespace nova {
namespace Ai {

// ============================================================
//  nova::Ai::Dataset — rows of named fields (CSV / JSONL)
//
//  Ek row = map<column, nova::Json>. CSV se aane wali values string
//  hoti hain (getDouble unhe number me badal deta hai), JSONL se
//  aane wali apne asli type me rehti hain.
//
//  Usage:
//      auto ds = nova::Ai::Dataset::fromCsvFile("data.csv");
//      ds.columns();                        // {"name", "age"}
//      ds.getString(0, "name");             // "Ram"
//      ds.getDouble(0, "age");              // 20.0
//
//      for (const auto& batch : ds.batches(32, /*shuffle*/ true, 42)) { ... }
//      nova::Ai::Dataset train, test;
//      ds.split(0.8, train, test, 42);
// ============================================================
class Dataset {
public:
    using Row = std::map<std::string, nova::Json>;
    using Batch = std::vector<Row>;

    Dataset() = default;

    // ---- loading ----
    static Dataset fromCsv(const std::string& csvText, bool hasHeader = true, char delimiter = ',');
    static Dataset fromCsvFile(const std::string& path, bool hasHeader = true, char delimiter = ',');
    static Dataset fromJsonl(const std::string& jsonlText);
    static Dataset fromJsonlFile(const std::string& path);

    // ---- rows ----
    void addRow(Row row);
    std::size_t size() const { return rows_.size(); }
    bool empty() const { return rows_.empty(); }
    const Row& row(std::size_t index) const;
    std::vector<std::string> columns() const { return columns_; }
    bool hasColumn(const std::string& name) const;

    std::string getString(std::size_t index, const std::string& column,
                          const std::string& fallback = "") const;
    double getDouble(std::size_t index, const std::string& column, double fallback = 0.0) const;

    // ---- batching / shuffle / split ----
    // shuffle=true par ek shuffled copy banti hai (original nahi badalta)
    std::vector<Batch> batches(std::size_t batchSize, bool shuffle = false,
                               std::uint64_t seed = 42) const;
    void shuffle(std::uint64_t seed = 42);
    // trainRatio = 0.0..1.0; pehle shuffle hota hai (seed ke saath)
    void split(double trainRatio, Dataset& train, Dataset& test, std::uint64_t seed = 42) const;
    Dataset slice(std::size_t begin, std::size_t end) const;

    // ---- iteration ----
    std::vector<Row>::const_iterator begin() const { return rows_.begin(); }
    std::vector<Row>::const_iterator end() const { return rows_.end(); }
    void forEach(const std::function<void(std::size_t, const Row&)>& fn) const;

    // ---- output ----
    std::string toJsonl() const;
    void saveJsonl(const std::string& path) const;

private:
    std::vector<Row> rows_;
    std::vector<std::string> columns_;

    void registerColumns(const Row& row);
};

} // namespace Ai
} // namespace nova
