#include <nova/Fuzzy.hpp>

#include <algorithm>
#include <cctype>

namespace nova {

std::string Fuzzy::normalize(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    bool pendingSpace = false;

    for (char raw : text) {
        const unsigned char c = static_cast<unsigned char>(raw);
        if (std::isspace(c)) {
            // shuruaat ke space ignore, beech ke multiple space ek
            if (!out.empty()) pendingSpace = true;
            continue;
        }
        if (pendingSpace) {
            out += ' ';
            pendingSpace = false;
        }
        out += static_cast<char>(std::tolower(c));
    }
    return out;
}

std::size_t Fuzzy::levenshtein(const std::string& a, const std::string& b, std::size_t maxDistance)
{
    const std::size_t n = a.size();
    const std::size_t m = b.size();

    if (n == 0) return m;
    if (m == 0) return n;

    // do rows hi kaafi hain
    std::vector<std::size_t> prev(m + 1);
    std::vector<std::size_t> cur(m + 1);
    for (std::size_t j = 0; j <= m; ++j) prev[j] = j;

    for (std::size_t i = 1; i <= n; ++i) {
        cur[0] = i;
        std::size_t rowMin = cur[0];
        for (std::size_t j = 1; j <= m; ++j) {
            const std::size_t cost = (a[i - 1] == b[j - 1]) ? 0u : 1u;
            std::size_t best = prev[j] + 1;                 // delete
            if (cur[j - 1] + 1 < best) best = cur[j - 1] + 1;   // insert
            if (prev[j - 1] + cost < best) best = prev[j - 1] + cost; // match/substitute
            cur[j] = best;
            if (best < rowMin) rowMin = best;
        }
        // poori row maxDistance se aage nikal gayi -> aur neeche sirf badhega
        if (maxDistance != kUnlimited && rowMin > maxDistance) return maxDistance + 1;
        prev.swap(cur);
    }
    return prev[m];
}

std::size_t Fuzzy::damerauLevenshtein(const std::string& a, const std::string& b)
{
    const std::size_t n = a.size();
    const std::size_t m = b.size();
    if (n == 0) return m;
    if (m == 0) return n;

    // OSA: teen rows (i-2, i-1, i)
    std::vector<std::size_t> row2(m + 1);
    std::vector<std::size_t> prev(m + 1);
    std::vector<std::size_t> cur(m + 1);

    for (std::size_t j = 0; j <= m; ++j) {
        prev[j] = j;
        row2[j] = j;
    }

    for (std::size_t i = 1; i <= n; ++i) {
        cur[0] = i;
        for (std::size_t j = 1; j <= m; ++j) {
            const std::size_t cost = (a[i - 1] == b[j - 1]) ? 0u : 1u;
            std::size_t best = prev[j] + 1;
            if (cur[j - 1] + 1 < best) best = cur[j - 1] + 1;
            if (prev[j - 1] + cost < best) best = prev[j - 1] + cost;
            // do akshar ka aapas me ulta hona (transposition)
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) {
                if (row2[j - 2] + 1 < best) best = row2[j - 2] + 1;
            }
            cur[j] = best;
        }
        row2.swap(prev);
        prev.swap(cur);
    }
    return prev[m];
}

double Fuzzy::jaro(const std::string& a, const std::string& b)
{
    const std::size_t n = a.size();
    const std::size_t m = b.size();
    if (n == 0 && m == 0) return 1.0;
    if (n == 0 || m == 0) return 0.0;

    // matching window
    std::size_t window = (std::max(n, m) / 2);
    if (window > 0) window -= 1;

    std::vector<bool> aMatched(n, false);
    std::vector<bool> bMatched(m, false);
    std::size_t matches = 0;

    for (std::size_t i = 0; i < n; ++i) {
        const std::size_t lo = (i > window) ? i - window : 0;
        std::size_t hi = i + window + 1;
        if (hi > m) hi = m;
        for (std::size_t j = lo; j < hi; ++j) {
            if (bMatched[j] || a[i] != b[j]) continue;
            aMatched[i] = true;
            bMatched[j] = true;
            ++matches;
            break;
        }
    }
    if (matches == 0) return 0.0;

    // transpositions: matched aksharon ka aapas ka order
    std::size_t transpositions = 0;
    std::size_t k = 0;
    for (std::size_t i = 0; i < n; ++i) {
        if (!aMatched[i]) continue;
        while (k < m && !bMatched[k]) ++k;
        if (k < m) {
            if (a[i] != b[k]) ++transpositions;
            ++k;
        }
    }

    const double md = static_cast<double>(matches);
    const double t = static_cast<double>(transpositions) / 2.0;
    return (md / static_cast<double>(n) + md / static_cast<double>(m) + (md - t) / md) / 3.0;
}

double Fuzzy::jaroWinkler(const std::string& a, const std::string& b, double prefixScale)
{
    const double j = jaro(a, b);
    if (j <= 0.7) return j;   // Winkler boost sirf achhe match par

    std::size_t prefix = 0;
    const std::size_t limit = std::min(std::min(a.size(), b.size()), static_cast<std::size_t>(4));
    while (prefix < limit && a[prefix] == b[prefix]) ++prefix;

    double boosted = j + static_cast<double>(prefix) * prefixScale * (1.0 - j);
    if (boosted > 1.0) boosted = 1.0;
    return boosted;
}

double Fuzzy::similarity(const std::string& a, const std::string& b)
{
    const std::string na = normalize(a);
    const std::string nb = normalize(b);
    if (na.empty() && nb.empty()) return 1.0;
    if (na.empty() || nb.empty()) return 0.0;

    const std::size_t longest = std::max(na.size(), nb.size());
    const std::size_t dist = levenshtein(na, nb);
    return 1.0 - static_cast<double>(dist) / static_cast<double>(longest);
}

std::vector<Fuzzy::Match> Fuzzy::bestMatches(const std::string& query,
                                             const std::vector<std::string>& candidates,
                                             std::size_t k, double threshold, bool normalizeFirst)
{
    std::vector<Match> out;
    const std::string q = normalizeFirst ? normalize(query) : query;

    for (const std::string& cand : candidates) {
        const std::string c = normalizeFirst ? normalize(cand) : cand;
        Match match;
        match.value = cand;
        match.distance = levenshtein(q, c);

        const std::size_t longest = std::max(q.size(), c.size());
        if (longest == 0) {
            match.score = 1.0;
        } else {
            match.score = 1.0 - static_cast<double>(match.distance) / static_cast<double>(longest);
        }
        if (match.score < threshold) continue;
        out.push_back(match);
    }

    // score ghatta hua, phir distance, phir naam — deterministic order
    std::sort(out.begin(), out.end(), [](const Match& x, const Match& y) {
        if (x.score != y.score) return x.score > y.score;
        if (x.distance != y.distance) return x.distance < y.distance;
        return x.value < y.value;
    });

    if (k != 0 && out.size() > k) out.resize(k);
    return out;
}

} // namespace nova
