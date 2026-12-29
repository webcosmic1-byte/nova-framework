// ============================================================
//  nova::QueryLog — implementation
// ============================================================

#include <nova/Database/QueryLog.hpp>

namespace nova {

std::string QueryLogEntry::summary() const
{
    std::string out = sql;
    if (!params.empty()) {
        out += "  [";
        for (std::size_t i = 0; i < params.size(); ++i) {
            if (i > 0) out += ", ";
            out += params[i].toString();
        }
        out += "]";
    }
    out += ok ? "  ok" : ("  ERROR: " + error);
    return out;
}

void QueryLog::add(const QueryLogEntry& entry)
{
    if (!enabled_) return;
    entries_.push_back(entry);
    if (callback_) callback_(entries_.back());
}

std::size_t QueryLog::errorCount() const
{
    std::size_t count = 0;
    for (const QueryLogEntry& entry : entries_) {
        if (!entry.ok) ++count;
    }
    return count;
}

double QueryLog::totalTimeMs() const
{
    double total = 0.0;
    for (const QueryLogEntry& entry : entries_) total += entry.milliseconds;
    return total;
}

} // namespace nova
