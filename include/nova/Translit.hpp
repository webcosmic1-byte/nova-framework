#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace nova {

// ============================================================
//  nova::Translit — Indian scripts -> Latin (roman), aur slug
//
//      nova::Translit::transliterate("नमस्ते दुनिया");   // "namaste duniyaa"
//      nova::Translit::transliterate("தமிழ்");          // "tamizh"
//      nova::Translit::transliterate("বাংলা", Translit::Script::Bengali);
//      nova::Translit::transliterateToDevanagari("bhaarat");  // "भारत"
//      nova::Translit::slugify("नमस्ते भारत!");         // "namaste-bhaarat"
//
//  Scheme: Devanagari-style ASCII romanization
//      अ a  आ aa  इ i  ई ii  उ u  ऊ uu  ऋ ri  ए e  ऐ ai  ओ o  औ au
//      क k  ख kh  ग g  घ gh  ङ ng  च ch  छ chh  ज j  झ jh  ञ ny
//      ट T  ठ Th  ड D  ढ Dh  ण N  त t  थ th  द d  ध dh  न n
//      प p  फ ph  ब b  भ bh  म m  य y  र r  ल l  ळ L  व v
//      श sh  ष Sh  स s  ह h   ं n (anusvara)   ः h (visarga)   ् (virama) = kuch nahi
//
//  Consonant ka inherent "a" agle akshar ke saath jata hai: "कमल" -> "kamal".
//  Word ke aakhir ka inherent "a" gir jata hai (Hindi convention) —
//  isliye "कमल" ka "kamal" milta hai, "kamala" nahi.
//  Isi wajah se script ke beech me aane wale ASCII/space par bhi "a" nahi lagta.
//
//  Limitations: conjunct cluster ka exact pronunciation nahi (anusvara ko
//  hamesha "n" likhte hain, "बंगला" -> "banga..." nahi "ban..."), aur
//  reverse mapping (Latin -> Devanagari) lossy hai (conjunct aur schwa
//  deletion wapas nahi aate).
// ============================================================
class Translit {
public:
    enum class Script {
        Devanagari,
        Bengali,
        Gurmukhi,
        Gujarati,
        Tamil,
        Telugu,
        Kannada,
        Malayalam,
        Unknown      // koi aur script (Latin, Oriya, ...)
    };

    // codepoint ka script (Indic blocks se)
    static Script scriptOf(char32_t cp);
    static const char* scriptName(Script script);
    static Script scriptByName(const std::string& name);   // "devanagari" etc.

    // auto-detect: har script-run apni table se, baaki text waise hi
    static std::string transliterate(const std::string& text);

    // ek hi script force karo
    static std::string transliterate(const std::string& text, Script script);

    // Latin -> Devanagari (greedy longest match; lossy, docs padho)
    static std::string transliterateToDevanagari(const std::string& latin);

    // ASCII URL slug — pehle Indian script romanize, phir nova::Slug
    static std::string slugify(const std::string& text, char separator = '-');

    // supported script names
    static std::vector<std::string> scriptNames();
};

} // namespace nova
