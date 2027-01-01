#include <nova/Translit.hpp>

#include <nova/String/Slug.hpp>
#include <nova/Unicode.hpp>

#include <algorithm>
#include <cctype>

namespace nova {

namespace {

// ek mapping: codepoint -> latin
struct Mapping {
    char32_t cp;
    const char* latin;
};

// ek script ka poora data (ISCII-jaisa layout, har script me thoda alag)
struct ScriptData {
    char32_t virama = 0;
    char32_t anusvara = 0;
    char32_t anusvara2 = 0;      // Gurmukhi ki tippi (0A70) jaisa dusra sign
    char32_t visarga = 0;
    char32_t nukta = 0;
    char32_t digitZero = 0;
    std::vector<Mapping> vowels;        // independent vowels
    std::vector<Mapping> consonants;    // base latin (inherent "a" ke bina)
    std::vector<Mapping> matras;        // vowel signs
    std::vector<Mapping> specials;      // om, danda, etc.
};

ScriptData devanagari()
{
    ScriptData d;
    d.virama = 0x094D;
    d.anusvara = 0x0902;
    d.visarga = 0x0903;
    d.nukta = 0x093C;
    d.digitZero = 0x0966;
    d.vowels = {{0x0905, "a"}, {0x0906, "aa"}, {0x0907, "i"}, {0x0908, "ii"},
                {0x0909, "u"}, {0x090A, "uu"}, {0x090B, "ri"}, {0x090C, "li"},
                {0x090F, "e"}, {0x0910, "ai"}, {0x0913, "o"}, {0x0914, "au"}};
    d.consonants = {{0x0915, "k"}, {0x0916, "kh"}, {0x0917, "g"}, {0x0918, "gh"}, {0x0919, "ng"},
                    {0x091A, "ch"}, {0x091B, "chh"}, {0x091C, "j"}, {0x091D, "jh"}, {0x091E, "ny"},
                    {0x091F, "T"}, {0x0920, "Th"}, {0x0921, "D"}, {0x0922, "Dh"}, {0x0923, "N"},
                    {0x0924, "t"}, {0x0925, "th"}, {0x0926, "d"}, {0x0927, "dh"}, {0x0928, "n"},
                    {0x092A, "p"}, {0x092B, "ph"}, {0x092C, "b"}, {0x092D, "bh"}, {0x092E, "m"},
                    {0x092F, "y"}, {0x0930, "r"}, {0x0932, "l"}, {0x0933, "L"}, {0x0934, "Ll"},
                    {0x0935, "v"}, {0x0936, "sh"}, {0x0937, "Sh"}, {0x0938, "s"}, {0x0939, "h"}};
    d.matras = {{0x093E, "aa"}, {0x093F, "i"}, {0x0940, "ii"}, {0x0941, "u"}, {0x0942, "uu"},
                {0x0943, "ri"}, {0x0944, "rii"}, {0x0947, "e"}, {0x0948, "ai"},
                {0x094B, "o"}, {0x094C, "au"}};
    d.specials = {{0x0950, "om"}, {0x0964, "."}, {0x0965, ".."}};
    return d;
}

ScriptData bengali()
{
    ScriptData d;
    d.virama = 0x09CD;
    d.anusvara = 0x0982;
    d.visarga = 0x0983;
    d.nukta = 0x09BC;
    d.digitZero = 0x09E6;
    d.vowels = {{0x0985, "a"}, {0x0986, "aa"}, {0x0987, "i"}, {0x0988, "ii"},
                {0x0989, "u"}, {0x098A, "uu"}, {0x098B, "ri"},
                {0x098F, "e"}, {0x0990, "ai"}, {0x0993, "o"}, {0x0994, "au"}};
    d.consonants = {{0x0995, "k"}, {0x0996, "kh"}, {0x0997, "g"}, {0x0998, "gh"}, {0x0999, "ng"},
                    {0x099A, "ch"}, {0x099B, "chh"}, {0x099C, "j"}, {0x099D, "jh"}, {0x099E, "ny"},
                    {0x099F, "T"}, {0x09A0, "Th"}, {0x09A1, "D"}, {0x09A2, "Dh"}, {0x09A3, "N"},
                    {0x09A4, "t"}, {0x09A5, "th"}, {0x09A6, "d"}, {0x09A7, "dh"}, {0x09A8, "n"},
                    {0x09AA, "p"}, {0x09AB, "ph"}, {0x09AC, "b"}, {0x09AD, "bh"}, {0x09AE, "m"},
                    {0x09AF, "y"}, {0x09B0, "r"}, {0x09B2, "l"},
                    {0x09B6, "sh"}, {0x09B7, "Sh"}, {0x09B8, "s"}, {0x09B9, "h"}};
    d.matras = {{0x09BE, "aa"}, {0x09BF, "i"}, {0x09C0, "ii"}, {0x09C1, "u"}, {0x09C2, "uu"},
                {0x09C3, "ri"}, {0x09C7, "e"}, {0x09C8, "ai"}, {0x09CB, "o"}, {0x09CC, "au"}};
    return d;
}

ScriptData gurmukhi()
{
    ScriptData d;
    d.virama = 0x0A4D;
    d.anusvara = 0x0A02;
    d.anusvara2 = 0x0A70;     // tippi
    d.visarga = 0x0A03;
    d.nukta = 0x0A3C;
    d.digitZero = 0x0A66;
    d.vowels = {{0x0A05, "a"}, {0x0A06, "aa"}, {0x0A07, "i"}, {0x0A08, "ii"},
                {0x0A09, "u"}, {0x0A0A, "uu"},
                {0x0A0F, "e"}, {0x0A10, "ai"}, {0x0A13, "o"}, {0x0A14, "au"}};
    d.consonants = {{0x0A15, "k"}, {0x0A16, "kh"}, {0x0A17, "g"}, {0x0A18, "gh"}, {0x0A19, "ng"},
                    {0x0A1A, "ch"}, {0x0A1B, "chh"}, {0x0A1C, "j"}, {0x0A1D, "jh"}, {0x0A1E, "ny"},
                    {0x0A1F, "T"}, {0x0A20, "Th"}, {0x0A21, "D"}, {0x0A22, "Dh"}, {0x0A23, "N"},
                    {0x0A24, "t"}, {0x0A25, "th"}, {0x0A26, "d"}, {0x0A27, "dh"}, {0x0A28, "n"},
                    {0x0A2A, "p"}, {0x0A2B, "ph"}, {0x0A2C, "b"}, {0x0A2D, "bh"}, {0x0A2E, "m"},
                    {0x0A2F, "y"}, {0x0A30, "r"}, {0x0A32, "l"},
                    {0x0A35, "v"}, {0x0A36, "sh"}, {0x0A38, "s"}, {0x0A39, "h"}};
    d.matras = {{0x0A3E, "aa"}, {0x0A3F, "i"}, {0x0A40, "ii"}, {0x0A41, "u"}, {0x0A42, "uu"},
                {0x0A47, "e"}, {0x0A48, "ai"}, {0x0A4B, "o"}, {0x0A4C, "au"}};
    d.specials = {{0x0A71, ""}};     // addak — gemination, alag se handle nahi
    return d;
}

ScriptData gujarati()
{
    ScriptData d;
    d.virama = 0x0ACD;
    d.anusvara = 0x0A82;
    d.visarga = 0x0A83;
    d.nukta = 0x0ABC;
    d.digitZero = 0x0AE6;
    d.vowels = {{0x0A85, "a"}, {0x0A86, "aa"}, {0x0A87, "i"}, {0x0A88, "ii"},
                {0x0A89, "u"}, {0x0A8A, "uu"}, {0x0A8B, "ri"},
                {0x0A8F, "e"}, {0x0A90, "ai"}, {0x0A93, "o"}, {0x0A94, "au"}};
    d.consonants = {{0x0A95, "k"}, {0x0A96, "kh"}, {0x0A97, "g"}, {0x0A98, "gh"}, {0x0A99, "ng"},
                    {0x0A9A, "ch"}, {0x0A9B, "chh"}, {0x0A9C, "j"}, {0x0A9D, "jh"}, {0x0A9E, "ny"},
                    {0x0A9F, "T"}, {0x0AA0, "Th"}, {0x0AA1, "D"}, {0x0AA2, "Dh"}, {0x0AA3, "N"},
                    {0x0AA4, "t"}, {0x0AA5, "th"}, {0x0AA6, "d"}, {0x0AA7, "dh"}, {0x0AA8, "n"},
                    {0x0AAA, "p"}, {0x0AAB, "ph"}, {0x0AAC, "b"}, {0x0AAD, "bh"}, {0x0AAE, "m"},
                    {0x0AAF, "y"}, {0x0AB0, "r"}, {0x0AB2, "l"}, {0x0AB3, "L"},
                    {0x0AB5, "v"}, {0x0AB6, "sh"}, {0x0AB7, "Sh"}, {0x0AB8, "s"}, {0x0AB9, "h"}};
    d.matras = {{0x0ABE, "aa"}, {0x0ABF, "i"}, {0x0AC0, "ii"}, {0x0AC1, "u"}, {0x0AC2, "uu"},
                {0x0AC3, "ri"}, {0x0AC7, "e"}, {0x0AC8, "ai"}, {0x0ACB, "o"}, {0x0ACC, "au"}};
    return d;
}

ScriptData tamil()
{
    ScriptData d;
    d.virama = 0x0BCD;
    d.anusvara = 0x0B82;
    d.visarga = 0x0B83;
    d.nukta = 0x0B3C;
    d.digitZero = 0x0BE6;
    d.vowels = {{0x0B85, "a"}, {0x0B86, "aa"}, {0x0B87, "i"}, {0x0B88, "ii"},
                {0x0B89, "u"}, {0x0B8A, "uu"},
                {0x0B8E, "e"}, {0x0B8F, "ee"}, {0x0B90, "ai"},
                {0x0B92, "o"}, {0x0B93, "oo"}, {0x0B94, "au"}};
    d.consonants = {{0x0B95, "k"}, {0x0B99, "ng"}, {0x0B9A, "ch"}, {0x0B9C, "j"}, {0x0B9E, "ny"},
                    {0x0B9F, "T"}, {0x0BA3, "N"}, {0x0BA4, "t"}, {0x0BA8, "n"}, {0x0BA9, "n"},
                    {0x0BAA, "p"}, {0x0BAE, "m"}, {0x0BAF, "y"},
                    {0x0BB0, "r"}, {0x0BB1, "r"}, {0x0BB2, "l"}, {0x0BB3, "L"}, {0x0BB4, "zh"},
                    {0x0BB5, "v"}, {0x0BB6, "sh"}, {0x0BB7, "Sh"}, {0x0BB8, "s"}, {0x0BB9, "h"}};
    d.matras = {{0x0BBE, "aa"}, {0x0BBF, "i"}, {0x0BC0, "ii"}, {0x0BC1, "u"}, {0x0BC2, "uu"},
                {0x0BC6, "e"}, {0x0BC7, "ee"}, {0x0BC8, "ai"},
                {0x0BCA, "o"}, {0x0BCB, "oo"}, {0x0BCC, "au"}};
    return d;
}

ScriptData telugu()
{
    ScriptData d;
    d.virama = 0x0C4D;
    d.anusvara = 0x0C02;
    d.visarga = 0x0C03;
    d.nukta = 0x0C3C;
    d.digitZero = 0x0C66;
    d.vowels = {{0x0C05, "a"}, {0x0C06, "aa"}, {0x0C07, "i"}, {0x0C08, "ii"},
                {0x0C09, "u"}, {0x0C0A, "uu"}, {0x0C0B, "ri"},
                {0x0C0E, "e"}, {0x0C0F, "ee"}, {0x0C10, "ai"},
                {0x0C12, "o"}, {0x0C13, "oo"}, {0x0C14, "au"}};
    d.consonants = {{0x0C15, "k"}, {0x0C16, "kh"}, {0x0C17, "g"}, {0x0C18, "gh"}, {0x0C19, "ng"},
                    {0x0C1A, "ch"}, {0x0C1B, "chh"}, {0x0C1C, "j"}, {0x0C1D, "jh"}, {0x0C1E, "ny"},
                    {0x0C1F, "T"}, {0x0C20, "Th"}, {0x0C21, "D"}, {0x0C22, "Dh"}, {0x0C23, "N"},
                    {0x0C24, "t"}, {0x0C25, "th"}, {0x0C26, "d"}, {0x0C27, "dh"}, {0x0C28, "n"},
                    {0x0C2A, "p"}, {0x0C2B, "ph"}, {0x0C2C, "b"}, {0x0C2D, "bh"}, {0x0C2E, "m"},
                    {0x0C2F, "y"}, {0x0C30, "r"}, {0x0C31, "r"}, {0x0C32, "l"}, {0x0C33, "L"},
                    {0x0C35, "v"}, {0x0C36, "sh"}, {0x0C37, "Sh"}, {0x0C38, "s"}, {0x0C39, "h"}};
    d.matras = {{0x0C3E, "aa"}, {0x0C3F, "i"}, {0x0C40, "ii"}, {0x0C41, "u"}, {0x0C42, "uu"},
                {0x0C43, "ri"}, {0x0C46, "e"}, {0x0C47, "ee"}, {0x0C48, "ai"},
                {0x0C4A, "o"}, {0x0C4B, "oo"}, {0x0C4C, "au"}};
    return d;
}

ScriptData kannada()
{
    ScriptData d;
    d.virama = 0x0CCD;
    d.anusvara = 0x0C82;
    d.visarga = 0x0C83;
    d.nukta = 0x0CBC;
    d.digitZero = 0x0CE6;
    d.vowels = {{0x0C85, "a"}, {0x0C86, "aa"}, {0x0C87, "i"}, {0x0C88, "ii"},
                {0x0C89, "u"}, {0x0C8A, "uu"}, {0x0C8B, "ri"},
                {0x0C8E, "e"}, {0x0C8F, "ee"}, {0x0C90, "ai"},
                {0x0C92, "o"}, {0x0C93, "oo"}, {0x0C94, "au"}};
    d.consonants = {{0x0C95, "k"}, {0x0C96, "kh"}, {0x0C97, "g"}, {0x0C98, "gh"}, {0x0C99, "ng"},
                    {0x0C9A, "ch"}, {0x0C9B, "chh"}, {0x0C9C, "j"}, {0x0C9D, "jh"}, {0x0C9E, "ny"},
                    {0x0C9F, "T"}, {0x0CA0, "Th"}, {0x0CA1, "D"}, {0x0CA2, "Dh"}, {0x0CA3, "N"},
                    {0x0CA4, "t"}, {0x0CA5, "th"}, {0x0CA6, "d"}, {0x0CA7, "dh"}, {0x0CA8, "n"},
                    {0x0CAA, "p"}, {0x0CAB, "ph"}, {0x0CAC, "b"}, {0x0CAD, "bh"}, {0x0CAE, "m"},
                    {0x0CAF, "y"}, {0x0CB0, "r"}, {0x0CB1, "r"}, {0x0CB2, "l"}, {0x0CB3, "L"},
                    {0x0CB5, "v"}, {0x0CB6, "sh"}, {0x0CB7, "Sh"}, {0x0CB8, "s"}, {0x0CB9, "h"}};
    d.matras = {{0x0CBE, "aa"}, {0x0CBF, "i"}, {0x0CC0, "ii"}, {0x0CC1, "u"}, {0x0CC2, "uu"},
                {0x0CC3, "ri"}, {0x0CC6, "e"}, {0x0CC7, "ee"}, {0x0CC8, "ai"},
                {0x0CCA, "o"}, {0x0CCB, "oo"}, {0x0CCC, "au"}};
    return d;
}

ScriptData malayalam()
{
    ScriptData d;
    d.virama = 0x0D4D;
    d.anusvara = 0x0D02;
    d.visarga = 0x0D03;
    d.nukta = 0x0D3C;
    d.digitZero = 0x0D66;
    d.vowels = {{0x0D05, "a"}, {0x0D06, "aa"}, {0x0D07, "i"}, {0x0D08, "ii"},
                {0x0D09, "u"}, {0x0D0A, "uu"}, {0x0D0B, "ri"},
                {0x0D0E, "e"}, {0x0D0F, "ee"}, {0x0D10, "ai"},
                {0x0D12, "o"}, {0x0D13, "oo"}, {0x0D14, "au"}};
    d.consonants = {{0x0D15, "k"}, {0x0D16, "kh"}, {0x0D17, "g"}, {0x0D18, "gh"}, {0x0D19, "ng"},
                    {0x0D1A, "ch"}, {0x0D1B, "chh"}, {0x0D1C, "j"}, {0x0D1D, "jh"}, {0x0D1E, "ny"},
                    {0x0D1F, "T"}, {0x0D20, "Th"}, {0x0D21, "D"}, {0x0D22, "Dh"}, {0x0D23, "N"},
                    {0x0D24, "t"}, {0x0D25, "th"}, {0x0D26, "d"}, {0x0D27, "dh"}, {0x0D28, "n"},
                    {0x0D2A, "p"}, {0x0D2B, "ph"}, {0x0D2C, "b"}, {0x0D2D, "bh"}, {0x0D2E, "m"},
                    {0x0D2F, "y"}, {0x0D30, "r"}, {0x0D31, "r"}, {0x0D32, "l"}, {0x0D33, "L"},
                    {0x0D34, "zh"}, {0x0D35, "v"},
                    {0x0D36, "sh"}, {0x0D37, "Sh"}, {0x0D38, "s"}, {0x0D39, "h"}};
    d.matras = {{0x0D3E, "aa"}, {0x0D3F, "i"}, {0x0D40, "ii"}, {0x0D41, "u"}, {0x0D42, "uu"},
                {0x0D43, "ri"}, {0x0D46, "e"}, {0x0D47, "ee"}, {0x0D48, "ai"},
                {0x0D4A, "o"}, {0x0D4B, "oo"}, {0x0D4C, "au"}};
    return d;
}

// ek hi baar banti hain (static local — thread-safe init C++11 se)
const std::vector<ScriptData>& allScripts()
{
    static const std::vector<ScriptData> data = {
        devanagari(),   // index 0 = Script::Devanagari
        bengali(),      // 1
        gurmukhi(),     // 2
        gujarati(),     // 3
        tamil(),        // 4
        telugu(),       // 5
        kannada(),      // 6
        malayalam()     // 7
    };
    return data;
}

int scriptIndex(Translit::Script script)
{
    switch (script) {
    case Translit::Script::Devanagari: return 0;
    case Translit::Script::Bengali: return 1;
    case Translit::Script::Gurmukhi: return 2;
    case Translit::Script::Gujarati: return 3;
    case Translit::Script::Tamil: return 4;
    case Translit::Script::Telugu: return 5;
    case Translit::Script::Kannada: return 6;
    case Translit::Script::Malayalam: return 7;
    default: return -1;
    }
}

const char* lookup(const std::vector<Mapping>& list, char32_t cp)
{
    for (const Mapping& m : list) {
        if (m.cp == cp) return m.latin;
    }
    return nullptr;
}

// ek script-run (ek hi script ke lagataar codepoints) ko latin me badlo
void appendRun(const std::vector<char32_t>& cps, std::size_t begin, std::size_t end,
               const ScriptData& d, std::string& out)
{
    bool pending = false;   // consonant ka inherent "a" abhi tak nahi likha

    for (std::size_t i = begin; i < end; ++i) {
        const char32_t cp = cps[i];

        // nukta: pichhle consonant ka hi hissa, kuch likhna nahi
        if (cp == d.nukta && d.nukta != 0) continue;

        // virama/halant: inherent "a" mar gaya
        if (cp == d.virama) {
            pending = false;
            continue;
        }

        const char* special = lookup(d.specials, cp);
        if (special != nullptr) {
            if (pending) {
                out += 'a';
                pending = false;
            }
            out += special;
            continue;
        }

        const char* matra = lookup(d.matras, cp);
        if (matra != nullptr) {
            pending = false;
            out += matra;
            continue;
        }

        if (cp == d.anusvara || (d.anusvara2 != 0 && cp == d.anusvara2)) {
            if (pending) {
                out += 'a';
                pending = false;
            }
            out += 'n';
            continue;
        }

        if (cp == d.visarga && d.visarga != 0) {
            if (pending) {
                out += 'a';
                pending = false;
            }
            out += 'h';
            continue;
        }

        const char* cons = lookup(d.consonants, cp);
        if (cons != nullptr) {
            if (pending) out += 'a';
            out += cons;
            pending = true;
            continue;
        }

        const char* vowel = lookup(d.vowels, cp);
        if (vowel != nullptr) {
            if (pending) {
                out += 'a';
                pending = false;
            }
            out += vowel;
            continue;
        }

        if (d.digitZero != 0 && cp >= d.digitZero && cp <= d.digitZero + 9) {
            if (pending) {
                out += 'a';
                pending = false;
            }
            out += static_cast<char>('0' + static_cast<char>(cp - d.digitZero));
            continue;
        }

        // script ka koi aur akshar (vowel/consonant region: block+0x04..block+0x39)
        // -> pehle pending "a" likh do. virama = block+0x4D hota hai.
        if (cp >= d.virama - 0x49 && cp <= d.virama - 0x14) {
            if (pending) {
                out += 'a';
                pending = false;
            }
        }
        // baaki signs (candra e/o jaise extra matra) chup-chaap chhod diye
    }
    // word ke aakhir ka inherent "a" nahi likhte (Hindi convention)
}

// ---- reverse (Latin -> Devanagari) ke liye entry ----
struct RevEntry {
    std::string latin;
    char32_t cp = 0;         // consonant ya independent vowel
    char32_t matraCp = 0;    // vowel ke liye uski matra (0 = matra nahi hai)
    bool consonant = false;
};

const std::vector<RevEntry>& devanagariReverse()
{
    static const std::vector<RevEntry> entries = []() {
        const ScriptData& d = allScripts()[0];
        std::vector<RevEntry> out;

        for (const Mapping& m : d.consonants) {
            RevEntry e;
            e.latin = m.latin;
            e.cp = m.cp;
            e.consonant = true;
            out.push_back(e);
        }
        for (const Mapping& m : d.vowels) {
            RevEntry e;
            e.latin = m.latin;
            e.cp = m.cp;
            e.consonant = false;
            // isi latin wali matra dhoondho
            for (const Mapping& mm : d.matras) {
                if (std::string(mm.latin) == e.latin) {
                    e.matraCp = mm.cp;
                    break;
                }
            }
            out.push_back(e);
        }
        // matras jinka koi independent vowel nahi (jaise "rii")
        for (const Mapping& mm : d.matras) {
            bool known = false;
            for (const RevEntry& e : out) {
                if (!e.consonant && e.latin == mm.latin) {
                    known = true;
                    break;
                }
            }
            if (known) continue;
            RevEntry e;
            e.latin = mm.latin;
            e.cp = mm.cp;
            e.matraCp = mm.cp;
            e.consonant = false;
            out.push_back(e);
        }

        // lamba pehle (greedy longest match), phir naam se — deterministic
        std::sort(out.begin(), out.end(), [](const RevEntry& a, const RevEntry& b) {
            if (a.latin.size() != b.latin.size()) return a.latin.size() > b.latin.size();
            return a.latin < b.latin;
        });
        return out;
    }();
    return entries;
}

} // namespace

Translit::Script Translit::scriptOf(char32_t cp)
{
    if (cp >= 0x0900 && cp <= 0x097F) return Script::Devanagari;
    if (cp >= 0x0980 && cp <= 0x09FF) return Script::Bengali;
    if (cp >= 0x0A00 && cp <= 0x0A7F) return Script::Gurmukhi;
    if (cp >= 0x0A80 && cp <= 0x0AFF) return Script::Gujarati;
    if (cp >= 0x0B80 && cp <= 0x0BFF) return Script::Tamil;
    if (cp >= 0x0C00 && cp <= 0x0C7F) return Script::Telugu;
    if (cp >= 0x0C80 && cp <= 0x0CFF) return Script::Kannada;
    if (cp >= 0x0D00 && cp <= 0x0D7F) return Script::Malayalam;
    return Script::Unknown;
}

const char* Translit::scriptName(Script script)
{
    switch (script) {
    case Script::Devanagari: return "devanagari";
    case Script::Bengali: return "bengali";
    case Script::Gurmukhi: return "gurmukhi";
    case Script::Gujarati: return "gujarati";
    case Script::Tamil: return "tamil";
    case Script::Telugu: return "telugu";
    case Script::Kannada: return "kannada";
    case Script::Malayalam: return "malayalam";
    default: return "unknown";
    }
}

Translit::Script Translit::scriptByName(const std::string& name)
{
    std::string key;
    for (char ch : name) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (std::isalnum(c)) key += static_cast<char>(std::tolower(c));
    }
    if (key == "devanagari" || key == "hindi") return Script::Devanagari;
    if (key == "bengali" || key == "bangla") return Script::Bengali;
    if (key == "gurmukhi" || key == "punjabi") return Script::Gurmukhi;
    if (key == "gujarati") return Script::Gujarati;
    if (key == "tamil") return Script::Tamil;
    if (key == "telugu") return Script::Telugu;
    if (key == "kannada") return Script::Kannada;
    if (key == "malayalam") return Script::Malayalam;
    return Script::Unknown;
}

std::vector<std::string> Translit::scriptNames()
{
    return {"devanagari", "bengali", "gurmukhi", "gujarati",
            "tamil", "telugu", "kannada", "malayalam"};
}

std::string Translit::transliterate(const std::string& text, Script script)
{
    const int index = scriptIndex(script);
    if (index < 0) return text;   // Unknown -> jaisa hai waisa

    const ScriptData& d = allScripts()[static_cast<std::size_t>(index)];
    const std::vector<char32_t> cps = Unicode::codepoints(text);

    std::string out;
    std::size_t i = 0;
    while (i < cps.size()) {
        if (scriptOf(cps[i]) != script) {
            // script ke bahar ka akshar (space, ASCII, doosri script) — waise hi
            out += Unicode::encode(cps[i]);
            ++i;
            continue;
        }
        std::size_t j = i;
        while (j < cps.size() && scriptOf(cps[j]) == script) ++j;
        appendRun(cps, i, j, d, out);
        i = j;
    }
    return out;
}

std::string Translit::transliterate(const std::string& text)
{
    const std::vector<char32_t> cps = Unicode::codepoints(text);

    std::string out;
    std::size_t i = 0;
    while (i < cps.size()) {
        const Script script = scriptOf(cps[i]);
        const int index = scriptIndex(script);
        if (index < 0) {
            out += Unicode::encode(cps[i]);
            ++i;
            continue;
        }
        std::size_t j = i;
        while (j < cps.size() && scriptOf(cps[j]) == script) ++j;
        appendRun(cps, i, j, allScripts()[static_cast<std::size_t>(index)], out);
        i = j;
    }
    return out;
}

std::string Translit::transliterateToDevanagari(const std::string& latin)
{
    const std::vector<RevEntry>& entries = devanagariReverse();

    std::string out;
    bool lastWasConsonant = false;
    bool vowelAfterConsonant = false;
    std::size_t i = 0;

    while (i < latin.size()) {
        // akshar (non-letter) -> waise hi
        const unsigned char c = static_cast<unsigned char>(latin[i]);
        if (!std::isalpha(c)) {
            out += latin[i];
            lastWasConsonant = false;
            vowelAfterConsonant = false;
            ++i;
            continue;
        }

        const RevEntry* found = nullptr;
        for (const RevEntry& e : entries) {
            if (e.latin.size() > latin.size() - i) continue;
            if (latin.compare(i, e.latin.size(), e.latin) == 0) {
                found = &e;
                break;   // lamba pehle aata hai, isliye pehla match hi best hai
            }
        }
        if (found == nullptr) {
            out += latin[i];   // unknown letter -> jaisa hai
            lastWasConsonant = false;
            vowelAfterConsonant = false;
            ++i;
            continue;
        }

        if (found->consonant) {
            // do consonant bina vowel ke lagatar -> pehle wale par virama
            if (lastWasConsonant && !vowelAfterConsonant) {
                out += Unicode::encode(allScripts()[0].virama);
            }
            out += Unicode::encode(found->cp);
            lastWasConsonant = true;
            vowelAfterConsonant = false;
        } else if (lastWasConsonant) {
            // consonant ke baad vowel -> matra (ya "a" to kuch nahi)
            if (found->latin != "a") {
                out += Unicode::encode(found->matraCp != 0 ? found->matraCp : found->cp);
            }
            vowelAfterConsonant = true;
        } else {
            out += Unicode::encode(found->cp);   // independent vowel
            lastWasConsonant = false;
            vowelAfterConsonant = false;
        }
        i += found->latin.size();
    }
    return out;
}

std::string Translit::slugify(const std::string& text, char separator)
{
    // 1) Indian script -> latin, 2) accents hatao, 3) nova::Slug
    std::string latin = transliterate(text);
    latin = Unicode::stripDiacritics(latin);
    return Slug::make(latin, separator);
}

} // namespace nova
