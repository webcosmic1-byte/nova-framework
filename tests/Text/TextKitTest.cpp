// ============================================================
//  Section K chunk 2 — Text kit ka self-check
//  (Fuzzy, Unicode, Translit)
//
//  cmake --build build --target TextKitTest && ./build/TextKitTest
//
//  NOTE: saare Indic literals \x escapes me likhe hain (MSVC ka source
//  charset /utf-8 ke bina UTF-8 bytes ko galat padh sakta hai).
// ============================================================

#include <nova/Fuzzy.hpp>
#include <nova/Test.hpp>
#include <nova/Translit.hpp>
#include <nova/Unicode.hpp>

#include <string>
#include <vector>

using nova::Fuzzy;
using nova::Translit;
using nova::Unicode;

// ---- Devanagari (UTF-8 bytes) ----
static const std::string kNamaste = "\xE0\xA4\xA8\xE0\xA4\xAE\xE0\xA4\xB8\xE0\xA5\x8D\xE0\xA4\xA4\xE0\xA5\x87";  // नमस्ते
static const std::string kBharat = "\xE0\xA4\xAD\xE0\xA4\xBE\xE0\xA4\xB0\xE0\xA4\xA4";                            // भारत
static const std::string kKamal = "\xE0\xA4\x95\xE0\xA4\xAE\xE0\xA4\xB2";                                        // कमल
static const std::string kRaam = "\xE0\xA4\xB0\xE0\xA4\xBE\xE0\xA4\xAE";                                         // राम
static const std::string kSanskrit = "\xE0\xA4\xB8\xE0\xA4\x82\xE0\xA4\xB8\xE0\xA5\x8D\xE0\xA4\x95\xE0\xA5\x83\xE0\xA4\xA4"; // संस्कृत
static const std::string kHindi = "\xE0\xA4\xB9\xE0\xA4\xBF\xE0\xA4\xA8\xE0\xA5\x8D\xE0\xA4\xA6\xE0\xA5\x80";     // हिन्दी
static const std::string kHai = "\xE0\xA4\xB9\xE0\xA5\x88";                                                      // है
static const std::string kMain = "\xE0\xA4\xAE\xE0\xA5\x88\xE0\xA4\x82";                                         // मैं
static const std::string kK = "\xE0\xA4\x95";                                                                    // क
static const std::string kDuniya = "\xE0\xA4\xA6\xE0\xA5\x81\xE0\xA4\xA8\xE0\xA4\xBF\xE0\xA4\xAF\xE0\xA4\xBE";   // दुनिया
static const std::string kPaaniiTwo = "\xE0\xA4\xAA\xE0\xA4\xBE\xE0\xA4\xA8\xE0\xA5\x80 \xE0\xA5\xA8";           // पानी २
static const std::string kDevanagari = "\xE0\xA4\xA6\xE0\xA5\x87\xE0\xA4\xB5\xE0\xA4\xA8\xE0\xA4\xBE\xE0\xA4\x97\xE0\xA4\xB0\xE0\xA5\x80"; // देवनागरी
static const std::string kShri = "\xC5\x9B\x72\xC4\xAB";                                                         // śrī

// ---- doosri scripts ----
static const std::string kBengaliNamaskar = "\xE0\xA6\xA8\xE0\xA6\xAE\xE0\xA6\xB8\xE0\xA7\x8D\xE0\xA6\x95\xE0\xA6\xBE\xE0\xA6\xB0"; // নমস্কার
static const std::string kTamil = "\xE0\xAE\xA4\xE0\xAE\xAE\xE0\xAE\xBF\xE0\xAE\xB4\xE0\xAF\x8D";              // தமிழ்
static const std::string kTelugu = "\xE0\xB0\xA4\xE0\xB1\x86\xE0\xB0\xB2\xE0\xB1\x81\xE0\xB0\x97\xE0\xB1\x81";  // తెలుగు
static const std::string kKannada = "\xE0\xB2\x95\xE0\xB2\xA8\xE0\xB3\x8D\xE0\xB2\xA8\xE0\xB2\xA1";             // ಕನ್ನಡ
static const std::string kMalayalam = "\xE0\xB4\xAE\xE0\xB4\xB2\xE0\xB4\xAF\xE0\xB4\xBE\xE0\xB4\xB3\xE0\xB4\x82"; // മലയാളം
static const std::string kGujarati = "\xE0\xAA\x97\xE0\xAB\x81\xE0\xAA\x9C\xE0\xAA\xB0\xE0\xAA\xBE\xE0\xAA\xA4"; // ગુજરાત
static const std::string kGurmukhi = "\xE0\xA8\xAA\xE0\xA9\xB0\xE0\xA8\x9C\xE0\xA8\xBE\xE0\xA8\xAC";             // ਪੰਜਾਬ

NOVA_TEST_MAIN("nova::Fuzzy + Unicode + Translit")
{
    // ============================================================
    //  Fuzzy
    // ============================================================
    NOVA_CHECK_EQ(Fuzzy::levenshtein("kitten", "sitting"), 3u);
    NOVA_CHECK_EQ(Fuzzy::levenshtein("", ""), 0u);
    NOVA_CHECK_EQ(Fuzzy::levenshtein("abc", ""), 3u);
    NOVA_CHECK_EQ(Fuzzy::levenshtein("", "abc"), 3u);
    NOVA_CHECK_EQ(Fuzzy::levenshtein("abc", "abc"), 0u);
    NOVA_CHECK_EQ(Fuzzy::levenshtein("namaste", "namaste"), 0u);
    NOVA_CHECK_EQ(Fuzzy::levenshtein("flaw", "lawn"), 2u);

    // early exit: limit se zyada hai to max + 1
    NOVA_CHECK_EQ(Fuzzy::levenshtein("kitten", "sitting", 2), 3u);
    NOVA_CHECK_EQ(Fuzzy::levenshtein("kitten", "sitting", 3), 3u);
    NOVA_CHECK_EQ(Fuzzy::levenshtein("kitten", "sitting", 10), 3u);
    NOVA_CHECK_EQ(Fuzzy::levenshtein("namaste", "namaste", 0), 0u);
    NOVA_CHECK_EQ(Fuzzy::levenshtein("abc", "xyz", 1), 2u);

    // Damerau: transposition ek hi edit
    NOVA_CHECK_EQ(Fuzzy::damerauLevenshtein("ab", "ba"), 1u);
    NOVA_CHECK_EQ(Fuzzy::levenshtein("ab", "ba"), 2u);
    NOVA_CHECK_EQ(Fuzzy::damerauLevenshtein("kitten", "sitting"), 3u);
    NOVA_CHECK_EQ(Fuzzy::damerauLevenshtein("", ""), 0u);
    NOVA_CHECK_EQ(Fuzzy::damerauLevenshtein("abc", ""), 3u);
    // OSA limitation: "ca" -> "abc" 3 deta hai (asli DL 2 hota hai)
    NOVA_CHECK_EQ(Fuzzy::damerauLevenshtein("ca", "abc"), 3u);

    // Jaro / Jaro-Winkler
    NOVA_CHECK_NEAR(Fuzzy::jaro("martha", "marhta"), 0.944444, 0.0005);
    NOVA_CHECK_NEAR(Fuzzy::jaroWinkler("martha", "marhta"), 0.961111, 0.0005);
    NOVA_CHECK_NEAR(Fuzzy::jaro("abc", "abc"), 1.0, 1e-9);
    NOVA_CHECK_NEAR(Fuzzy::jaro("abc", "xyz"), 0.0, 1e-9);
    NOVA_CHECK_NEAR(Fuzzy::jaro("", ""), 1.0, 1e-9);
    NOVA_CHECK_NEAR(Fuzzy::jaro("abc", ""), 0.0, 1e-9);
    NOVA_CHECK_NEAR(Fuzzy::jaroWinkler("dwayne", "duane"), 0.840000, 0.01);
    NOVA_CHECK_TRUE(Fuzzy::jaroWinkler("martha", "marhta") >= Fuzzy::jaro("martha", "marhta"));

    // similarity 0..1
    NOVA_CHECK_NEAR(Fuzzy::similarity("namaste", "namaste"), 1.0, 1e-9);
    NOVA_CHECK_NEAR(Fuzzy::similarity("", ""), 1.0, 1e-9);
    NOVA_CHECK_NEAR(Fuzzy::similarity("abc", ""), 0.0, 1e-9);
    NOVA_CHECK_NEAR(Fuzzy::similarity("namaste", "namast"), 6.0 / 7.0, 1e-9);
    NOVA_CHECK_TRUE(Fuzzy::similarity("namaste", "namaste") <= 1.0);
    NOVA_CHECK_TRUE(Fuzzy::similarity("abc", "xyz") >= 0.0);

    // normalize
    NOVA_CHECK_STR_EQ(Fuzzy::normalize("  Hello   World  "), "hello world");
    NOVA_CHECK_STR_EQ(Fuzzy::normalize("\t a \n b "), "a b");
    NOVA_CHECK_STR_EQ(Fuzzy::normalize(""), "");
    NOVA_CHECK_STR_EQ(Fuzzy::normalize("   "), "");
    NOVA_CHECK_STR_EQ(Fuzzy::normalize("Namaste"), "namaste");

    // bestMatches
    {
        const std::vector<std::string> candidates = {"namaste", "namaskar", "dhanyavad", "Namaste"};
        const std::vector<Fuzzy::Match> hits = Fuzzy::bestMatches("namast", candidates, 2, 0.5);
        NOVA_CHECK_EQ(hits.size(), 2u);
        NOVA_CHECK_STR_EQ(hits[0].value, "Namaste");     // same score -> naam se pehle
        NOVA_CHECK_STR_EQ(hits[1].value, "namaste");
        NOVA_CHECK_NEAR(hits[0].score, 6.0 / 7.0, 1e-9);
        NOVA_CHECK_EQ(hits[0].distance, 1u);

        // bahut ooncha threshold sab hata deta hai (best score 6/7 ~ 0.857)
        const std::vector<Fuzzy::Match> none = Fuzzy::bestMatches("namast", candidates, 3, 0.99);
        NOVA_CHECK_EQ(none.size(), 0u);
        // 0.8 se upar sirf "namast" ke kareeb wale
        NOVA_CHECK_EQ(Fuzzy::bestMatches("namast", candidates, 3, 0.8).size(), 2u);

        // k = 0 -> saare (threshold ke andar)
        const std::vector<Fuzzy::Match> all = Fuzzy::bestMatches("namast", candidates, 0, 0.0);
        NOVA_CHECK_EQ(all.size(), 4u);
        NOVA_CHECK_TRUE(all[0].score >= all[3].score);

        // khaali candidates
        const std::vector<std::string> empty = {};
        NOVA_CHECK_EQ(Fuzzy::bestMatches("namast", empty, 3, 0.0).size(), 0u);

        // normalizeFirst = false -> case sensitive
        const std::vector<Fuzzy::Match> raw = Fuzzy::bestMatches("Namast", candidates, 1, 0.5, false);
        NOVA_CHECK_EQ(raw.size(), 1u);
        NOVA_CHECK_STR_EQ(raw[0].value, "Namaste");
    }

    // ============================================================
    //  Unicode
    // ============================================================
    NOVA_CHECK_EQ(Unicode::length(kNamaste), 6u);
    NOVA_CHECK_EQ(Unicode::length(kNamaste), 6u);
    NOVA_CHECK_EQ(kNamaste.size(), 18u);
    NOVA_CHECK_EQ(Unicode::length("abc"), 3u);
    NOVA_CHECK_EQ(Unicode::length(""), 0u);
    NOVA_CHECK_EQ(Unicode::length("\xC3\xA9"), 1u);            // é
    NOVA_CHECK_EQ(Unicode::codepointLength(kNamaste), 6u);

    {
        const std::vector<char32_t> cps = Unicode::codepoints(kNamaste);
        NOVA_CHECK_EQ(cps.size(), 6u);
        NOVA_CHECK_EQ(cps[0], 0x0928u);
        NOVA_CHECK_EQ(cps[3], 0x094Du);
        NOVA_CHECK_EQ(Unicode::codepoints("").size(), 0u);
        // invalid byte -> U+FFFD, ek byte aage
        const std::vector<char32_t> bad = Unicode::codepoints("a\xFFz");
        NOVA_CHECK_EQ(bad.size(), 3u);
        NOVA_CHECK_EQ(bad[0], static_cast<char32_t>('a'));
        NOVA_CHECK_EQ(bad[1], 0xFFFDu);
        NOVA_CHECK_EQ(bad[2], static_cast<char32_t>('z'));
    }

    NOVA_CHECK_STR_EQ(Unicode::substr(kNamaste, 0, 2), "\xE0\xA4\xA8\xE0\xA4\xAE");   // नम
    NOVA_CHECK_STR_EQ(Unicode::substr(kNamaste, 2, 2), "\xE0\xA4\xB8\xE0\xA5\x8D");   // स्
    NOVA_CHECK_STR_EQ(Unicode::substr(kNamaste, 2, 3),
                      "\xE0\xA4\xB8\xE0\xA5\x8D\xE0\xA4\xA4");                         // स्त
    NOVA_CHECK_STR_EQ(Unicode::substr(kNamaste, 4), "\xE0\xA4\xA4\xE0\xA5\x87");      // ते
    NOVA_CHECK_STR_EQ(Unicode::substr("abc", 1), "bc");
    NOVA_CHECK_STR_EQ(Unicode::substr("abc", 1, 1), "b");
    NOVA_CHECK_STR_EQ(Unicode::substr("abc", 99), "");
    NOVA_CHECK_STR_EQ(Unicode::substr("abc", 0, 0), "");

    NOVA_CHECK_STR_EQ(Unicode::encode(0x0928), "\xE0\xA4\xA8");
    NOVA_CHECK_STR_EQ(Unicode::encode('a'), "a");
    NOVA_CHECK_STR_EQ(Unicode::encode(0xE9), "\xC3\xA9");
    NOVA_CHECK_EQ(Unicode::encode(0x1F600).size(), 4u);
    NOVA_CHECK_STR_EQ(Unicode::encode(0xD800), "\xEF\xBF\xBD");     // surrogate -> U+FFFD
    NOVA_CHECK_STR_EQ(Unicode::encode(0x110000), "\xEF\xBF\xBD");   // range ke bahar

    // validation
    NOVA_CHECK_TRUE(Unicode::isValidUtf8(""));
    NOVA_CHECK_TRUE(Unicode::isValidUtf8("hello"));
    NOVA_CHECK_TRUE(Unicode::isValidUtf8(kNamaste));
    NOVA_CHECK_TRUE(Unicode::isValidUtf8("\xC3\xA9"));
    NOVA_CHECK_TRUE(Unicode::isValidUtf8("\xF0\x9F\x98\x80"));
    NOVA_CHECK_FALSE(Unicode::isValidUtf8("\xFF"));
    NOVA_CHECK_FALSE(Unicode::isValidUtf8("\x80"));
    NOVA_CHECK_FALSE(Unicode::isValidUtf8("\xC0\xAF"));          // overlong
    NOVA_CHECK_FALSE(Unicode::isValidUtf8("\xED\xA0\x80"));      // surrogate
    NOVA_CHECK_FALSE(Unicode::isValidUtf8("\xE0\xA4"));          // adhura
    NOVA_CHECK_FALSE(Unicode::isValidUtf8("a\xC3"));

    NOVA_CHECK_STR_EQ(Unicode::replaceInvalid("a\xFF" "b"), "a\xEF\xBF\xBD" "b");
    NOVA_CHECK_STR_EQ(Unicode::replaceInvalid(kNamaste), kNamaste);
    NOVA_CHECK_STR_EQ(Unicode::replaceInvalid("a\xFF" "b", "?"), "a?b");
    NOVA_CHECK_STR_EQ(Unicode::replaceInvalid(""), "");

    // case
    NOVA_CHECK_STR_EQ(Unicode::toLower("HeLLo"), "hello");
    NOVA_CHECK_STR_EQ(Unicode::toUpper("hello"), "HELLO");
    NOVA_CHECK_STR_EQ(Unicode::toLower("CAF\xC3\x89"), "caf\xC3\xA9");     // CAFÉ -> café
    NOVA_CHECK_STR_EQ(Unicode::toUpper("caf\xC3\xA9"), "CAF\xC3\x89");
    NOVA_CHECK_STR_EQ(Unicode::toLower(kNamaste), kNamaste);               // Devanagari me case nahi
    NOVA_CHECK_STR_EQ(Unicode::toUpper(kNamaste), kNamaste);
    NOVA_CHECK_STR_EQ(Unicode::toLower(""), "");
    NOVA_CHECK_STR_EQ(Unicode::caseFold("HELLO"), "hello");
    NOVA_CHECK_STR_EQ(Unicode::caseFold("Stra\xC3\x9F" "e"), "strasse");   // ß -> ss
    NOVA_CHECK_STR_EQ(Unicode::caseFold(kNamaste), kNamaste);

    // combining marks / clusters
    NOVA_CHECK_TRUE(Unicode::isCombiningMark(0x0301));
    NOVA_CHECK_TRUE(Unicode::isCombiningMark(0x094D));      // virama
    NOVA_CHECK_TRUE(Unicode::isCombiningMark(0x093E));      // aa matra
    NOVA_CHECK_TRUE(Unicode::isCombiningMark(0x0902));      // anusvara
    NOVA_CHECK_FALSE(Unicode::isCombiningMark('a'));
    NOVA_CHECK_FALSE(Unicode::isCombiningMark(0x0928));     // न

    NOVA_CHECK_EQ(Unicode::graphemes(kNamaste).size(), 4u);   // न | म | स् | ते
    NOVA_CHECK_EQ(Unicode::graphemeLength(kNamaste), 4u);
    NOVA_CHECK_EQ(Unicode::graphemes("abc").size(), 3u);
    NOVA_CHECK_EQ(Unicode::graphemes("").size(), 0u);
    NOVA_CHECK_EQ(Unicode::graphemes("a\xCC\x81" "b").size(), 2u);   // a + combining acute
    NOVA_CHECK_STR_EQ(Unicode::graphemes("a\xCC\x81" "b")[0], "a\xCC\x81");

    // width
    NOVA_CHECK_EQ(Unicode::width("abc"), 3u);
    NOVA_CHECK_EQ(Unicode::width(""), 0u);
    NOVA_CHECK_EQ(Unicode::width(kNamaste), 4u);             // 4 base, 2 combining
    NOVA_CHECK_EQ(Unicode::width("\xE6\x97\xA5\xE6\x9C\xAC"), 4u);   // 日本 -> 2+2
    NOVA_CHECK_EQ(Unicode::codepointWidth('a'), 1u);
    NOVA_CHECK_EQ(Unicode::codepointWidth(0x0301), 0u);
    NOVA_CHECK_EQ(Unicode::codepointWidth('\n'), 0u);
    NOVA_CHECK_EQ(Unicode::codepointWidth(0x65E5), 2u);

    // stripDiacritics
    NOVA_CHECK_STR_EQ(Unicode::stripDiacritics("caf\xC3\xA9"), "cafe");
    NOVA_CHECK_STR_EQ(Unicode::stripDiacritics("na\xC3\xAFve"), "naive");
    NOVA_CHECK_STR_EQ(Unicode::stripDiacritics(kShri), "sri");
    NOVA_CHECK_STR_EQ(Unicode::stripDiacritics("plain"), "plain");
    NOVA_CHECK_STR_EQ(Unicode::stripDiacritics(""), "");
    NOVA_CHECK_STR_EQ(Unicode::stripDiacritics(kNamaste), kNamaste);   // Indic ko chhua nahi

    // ============================================================
    //  Translit
    // ============================================================
    NOVA_CHECK_STR_EQ(Translit::transliterate(kNamaste), "namaste");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kBharat), "bhaarat");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kKamal), "kamal");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kRaam), "raam");   // aakhir ka inherent "a" girta hai
    NOVA_CHECK_STR_EQ(Translit::transliterate(kSanskrit), "sanskrit");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kHindi), "hindii");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kHai), "hai");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kMain), "main");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kK), "k");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kDuniya), "duniyaa");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kPaaniiTwo), "paanii 2");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kDevanagari), "devanaagarii");

    // doosri scripts
    NOVA_CHECK_STR_EQ(Translit::transliterate(kBengaliNamaskar), "namaskaar");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kTamil), "tamizh");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kTelugu), "telugu");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kKannada), "kannaD");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kMalayalam), "malayaaLan");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kGujarati), "gujaraat");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kGurmukhi), "panjaab");

    // script detect
    NOVA_CHECK_TRUE(Translit::scriptOf(0x0928) == Translit::Script::Devanagari);
    NOVA_CHECK_TRUE(Translit::scriptOf(0x09A8) == Translit::Script::Bengali);
    NOVA_CHECK_TRUE(Translit::scriptOf(0x0A2A) == Translit::Script::Gurmukhi);
    NOVA_CHECK_TRUE(Translit::scriptOf(0x0A97) == Translit::Script::Gujarati);
    NOVA_CHECK_TRUE(Translit::scriptOf(0x0BA4) == Translit::Script::Tamil);
    NOVA_CHECK_TRUE(Translit::scriptOf(0x0C24) == Translit::Script::Telugu);
    NOVA_CHECK_TRUE(Translit::scriptOf(0x0C95) == Translit::Script::Kannada);
    NOVA_CHECK_TRUE(Translit::scriptOf(0x0D2E) == Translit::Script::Malayalam);
    NOVA_CHECK_TRUE(Translit::scriptOf('a') == Translit::Script::Unknown);
    NOVA_CHECK_STR_EQ(std::string(Translit::scriptName(Translit::Script::Devanagari)), "devanagari");
    NOVA_CHECK_STR_EQ(std::string(Translit::scriptName(Translit::Script::Unknown)), "unknown");
    NOVA_CHECK_TRUE(Translit::scriptByName("Tamil") == Translit::Script::Tamil);
    NOVA_CHECK_TRUE(Translit::scriptByName("hindi") == Translit::Script::Devanagari);
    NOVA_CHECK_TRUE(Translit::scriptByName("klingon") == Translit::Script::Unknown);
    NOVA_CHECK_EQ(Translit::scriptNames().size(), 8u);

    // forced script + mixed text
    NOVA_CHECK_STR_EQ(Translit::transliterate(kNamaste, Translit::Script::Devanagari), "namaste");
    NOVA_CHECK_STR_EQ(Translit::transliterate("hello", Translit::Script::Tamil), "hello");
    NOVA_CHECK_STR_EQ(Translit::transliterate(kNamaste + " namaste"), "namaste namaste");
    NOVA_CHECK_STR_EQ(Translit::transliterate(""), "");
    NOVA_CHECK_STR_EQ(Translit::transliterate("plain ascii"), "plain ascii");
    // do script ek saath
    NOVA_CHECK_STR_EQ(Translit::transliterate(kBharat + " " + kTamil), "bhaarat tamizh");

    // reverse: Latin -> Devanagari
    NOVA_CHECK_STR_EQ(Translit::transliterateToDevanagari("namaste"), kNamaste);
    NOVA_CHECK_STR_EQ(Translit::transliterateToDevanagari("bhaarat"), kBharat);
    NOVA_CHECK_STR_EQ(Translit::transliterateToDevanagari("raam"), kRaam);
    NOVA_CHECK_STR_EQ(Translit::transliterateToDevanagari(""), "");
    NOVA_CHECK_STR_EQ(Translit::transliterateToDevanagari("ka"), kK);
    // roundtrip
    NOVA_CHECK_STR_EQ(Translit::transliterate(Translit::transliterateToDevanagari("namaste")), "namaste");
    NOVA_CHECK_STR_EQ(Translit::transliterate(Translit::transliterateToDevanagari("bhaarat")), "bhaarat");

    // slugify (nova::Slug par bana hai)
    NOVA_CHECK_STR_EQ(Translit::slugify(kNamaste + " " + kBharat), "namaste-bhaarat");
    NOVA_CHECK_STR_EQ(Translit::slugify("Hello, World! 2026"), "hello-world-2026");
    NOVA_CHECK_STR_EQ(Translit::slugify("caf\xC3\xA9"), "cafe");
    NOVA_CHECK_STR_EQ(Translit::slugify(kBharat, '_'), "bhaarat");
    NOVA_CHECK_STR_EQ(Translit::slugify(kTamil), "tamizh");
    NOVA_CHECK_STR_EQ(Translit::slugify(""), "");
    NOVA_CHECK_STR_EQ(Translit::slugify("!!!"), "");
    NOVA_CHECK_STR_EQ(Translit::slugify(kMalayalam), "malayaalan");
}
NOVA_TEST_END();
