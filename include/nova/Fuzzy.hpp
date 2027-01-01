#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::Fuzzy — spelling mistakes / "aasa-paas ka naam" dhoondhna
//
//      nova::Fuzzy::levenshtein("kitten", "sitting");            // 3
//      nova::Fuzzy::levenshtein("kitten", "sitting", 2);         // 3 (= max+1)
//      nova::Fuzzy::damerauLevenshtein("namaste", "namstae");    // 1
//      nova::Fuzzy::jaroWinkler("martha", "marhta");             // ~0.96
//      nova::Fuzzy::similarity("namaste", "namaste");            // 1.0
//
//      auto hits = nova::Fuzzy::bestMatches("namast", {"namaste", "namaskar", "dhanyavad"}, 2, 0.5);
//      // hits[0].value == "namaste"
//
//  Sab functions deterministic hain (koi random/thread nahi).
// ============================================================
class Fuzzy {
public:
    // "koi limit nahi" ke liye maxDistance
    static constexpr std::size_t kUnlimited = static_cast<std::size_t>(-1);

    struct Match {
        std::string value;
        double score = 0.0;      // 0..1, jitna bada utna achha
        std::size_t distance = 0;
    };

    // Levenshtein (insert/delete/substitute, cost 1 each).
    // maxDistance diya to jaldi nikal jata hai: agar asli distance
    // maxDistance se zyada hai to maxDistance + 1 return hota hai.
    static std::size_t levenshtein(const std::string& a, const std::string& b,
                                   std::size_t maxDistance = kUnlimited);

    // Damerau-Levenshtein (adjacent transposition = 1 edit).
    // NOTE: restricted (OSA) version hai — "ca" -> "abc" jaisi
    // overlapping transposition wale case me thoda zyada deta hai.
    static std::size_t damerauLevenshtein(const std::string& a, const std::string& b);

    // Jaro similarity (0..1)
    static double jaro(const std::string& a, const std::string& b);

    // Jaro-Winkler (common prefix ka bonus, prefixScale default 0.1)
    static double jaroWinkler(const std::string& a, const std::string& b, double prefixScale = 0.1);

    // 0..1 similarity = 1 - levenshtein/max(len) (normalize ke baad)
    static double similarity(const std::string& a, const std::string& b);

    // lowercase + trim + ek se zyada space ko ek space
    static std::string normalize(const std::string& text);

    // candidates ko score ke hisaab se rank karta hai.
    // threshold se neeche wale nikal jaate hain, top k return hote hain.
    // normalizeFirst = true -> query aur candidates dono normalize hote hain.
    static std::vector<Match> bestMatches(const std::string& query,
                                          const std::vector<std::string>& candidates,
                                          std::size_t k = 3, double threshold = 0.0,
                                          bool normalizeFirst = true);
};

} // namespace nova
