#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include <nova/Database/Value.hpp>

namespace nova {

// ============================================================
//  nova::QueryLogEntry — ek statement ka record
//
//      sql          : jo SQL chala (bind ke ? ke saath)
//      params       : bind ki hui values
//      milliseconds : kitna time laga
//      rows         : SELECT me rows ki ginti, DML me affected rows
//      ok           : chala ya fail hua
//      error        : fail hua to message
// ============================================================
struct QueryLogEntry {
    std::string sql;
    std::vector<Value> params;
    double milliseconds = 0.0;
    long long rows = 0;
    bool ok = true;
    std::string error;

    // "sql  [p1, p2]" jaisa ek line ka summary (debug print ke liye)
    std::string summary() const;
};

// ============================================================
//  nova::QueryLog — har statement ka hisaab
//
//      conn.setLogging(true);
//      conn.query("SELECT * FROM users WHERE age > ?", {18});
//      conn.queryCount();      // 1
//      conn.log()[0].sql;      // "SELECT * FROM users WHERE age > ?"
//      conn.totalTimeMs();     // ~0.05
//      conn.clearLog();
//
//  setLogging(false) karne par naye entries record nahi hote (purane
//  waise hi rehte hain). Callback har entry par turant bulaya jaata hai.
// ============================================================
class QueryLog {
public:
    using Callback = std::function<void(const QueryLogEntry&)>;

    void setEnabled(bool on) { enabled_ = on; }
    bool enabled() const { return enabled_; }

    void add(const QueryLogEntry& entry);

    const std::vector<QueryLogEntry>& entries() const { return entries_; }
    std::size_t count() const { return entries_.size(); }
    std::size_t errorCount() const;
    double totalTimeMs() const;

    void clear() { entries_.clear(); }

    void setCallback(Callback callback) { callback_ = std::move(callback); }

private:
    bool enabled_ = true;
    std::vector<QueryLogEntry> entries_;
    Callback callback_;
};

} // namespace nova
