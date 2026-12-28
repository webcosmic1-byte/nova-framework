// ============================================================
//  nova::QueryString — implementation
// ============================================================

#include <nova/Format/QueryString.hpp>
#include <nova/Format/FormatError.hpp>

#include <nova/Encoding/Url.hpp>

namespace nova {

std::vector<QueryString::Pair> QueryString::parse(std::string_view query)
{
    std::vector<Pair> pairs;

    std::size_t start = 0;
    if (!query.empty() && query[0] == '?') start = 1;

    while (start <= query.size()) {
        std::size_t amp = query.find('&', start);
        if (amp == std::string_view::npos) amp = query.size();
        const std::string_view piece = query.substr(start, amp - start);
        start = amp + 1;

        if (piece.empty()) continue;

        const std::size_t eq = piece.find('=');
        try {
            if (eq == std::string_view::npos) {
                pairs.emplace_back(Url::decodeForm(piece), std::string());
            } else {
                pairs.emplace_back(Url::decodeForm(piece.substr(0, eq)), Url::decodeForm(piece.substr(eq + 1)));
            }
        } catch (const std::exception& e) {
            // "?q=100%" jaise input par EncodingError nahi — Format contract ke hisaab se FormatError
            throw FormatError(std::string("QueryString::parse: galat percent-encoding: ") + e.what());
        }
    }
    return pairs;
}

std::string QueryString::build(const std::vector<Pair>& pairs)
{
    std::string out;
    for (const auto& p : pairs) {
        if (!out.empty()) out += '&';
        out += Url::encodeForm(p.first);
        out += '=';
        out += Url::encodeForm(p.second);
    }
    return out;
}

bool QueryString::has(std::string_view query, std::string_view key)
{
    for (const auto& p : parse(query)) {
        if (p.first == key) return true;
    }
    return false;
}

std::string QueryString::get(std::string_view query, std::string_view key, const std::string& fallback)
{
    for (const auto& p : parse(query)) {
        if (p.first == key) return p.second;
    }
    return fallback;
}

std::string QueryString::set(std::string_view query, std::string_view key, std::string_view value)
{
    std::vector<Pair> pairs = parse(query);
    bool found = false;
    for (auto& p : pairs) {
        if (p.first == key) {
            p.second = std::string(value);
            found = true;
            break;
        }
    }
    if (!found) pairs.emplace_back(std::string(key), std::string(value));
    return build(pairs);
}

std::string QueryString::remove(std::string_view query, std::string_view key)
{
    std::vector<Pair> pairs = parse(query);
    std::vector<Pair> kept;
    for (const auto& p : pairs) {
        if (p.first != key) kept.push_back(p);
    }
    return build(kept);
}

} // namespace nova
