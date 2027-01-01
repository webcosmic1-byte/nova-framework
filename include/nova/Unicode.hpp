#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::Unicode — UTF-8 ke saath kaam karne wale chhote helpers
//
//      std::string s = "\xE0\xA4\xA8\xE0\xA4\xAE\xE0\xA4\xB8\xE0\xA5\x8D\xE0\xA4\xA4\xE0\xA5\x87";  // "नमस्ते"
//      nova::Unicode::length(s);          // 6 (codepoints, bytes 18 nahi)
//      nova::Unicode::graphemes(s).size(); // 4 clusters: na | ma | s+virama | ta+e
//      nova::Unicode::isValidUtf8(s);     // true
//
//  Limitation: ye poora UAX #29 grapheme cluster nahi hai. Cluster ka
//  simple rule: base codepoint + uske baad aane wale combining marks
//  (Indic matra/virama/anusvara, Latin accents, ZWJ) usi cluster me.
//  Emoji ZWJ sequence / flag / skin-tone wale cases galat ho sakte hain.
// ============================================================
class Unicode {
public:
    // "aakhir tak" ke liye
    static constexpr std::size_t npos = static_cast<std::size_t>(-1);

    // ---- decode / encode ----
    // invalid byte par U+FFFD milta hai aur ek byte aage badhta hai
    static std::vector<char32_t> codepoints(const std::string& text);
    static std::size_t length(const std::string& text);          // codepoints me
    static std::string substr(const std::string& text, std::size_t startCodepoint,
                              std::size_t count = npos);
    static std::string encode(char32_t cp);                      // codepoint -> UTF-8
    static std::size_t codepointLength(const std::string& text); // sirf ginti (fast)

    // ---- validation ----
    static bool isValidUtf8(const std::string& text);
    // invalid bytes ki jagah replacement (default U+FFFD)
    static std::string replaceInvalid(const std::string& text,
                                      const std::string& replacement = "\xEF\xBF\xBD");

    // ---- case ----
    // ASCII + Latin-1 + Latin Extended-A (basic pairs). Devanagari/Indic me
    // case hi nahi hota, wo waise hi rehta hai (safe).
    static std::string toLower(const std::string& text);
    static std::string toUpper(const std::string& text);
    // lowercase + kuch common folds (ß -> ss, İ -> i, final sigma -> sigma)
    static std::string caseFold(const std::string& text);

    // ---- clusters / width ----
    static bool isCombiningMark(char32_t cp);
    static std::vector<std::string> graphemes(const std::string& text);
    static std::size_t graphemeLength(const std::string& text);
    static std::size_t codepointWidth(char32_t cp);   // 0, 1 ya 2
    static std::size_t width(const std::string& text);  // terminal columns

    // ---- diacritics ----
    // Latin-1 Supplement + Latin Extended-A ke accents hata ke base ASCII
    // ("café" -> "cafe", "śrī" -> "sri"). Indic scripts ko chhua nahi jata.
    static std::string stripDiacritics(const std::string& text);
};

} // namespace nova
