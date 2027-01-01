#include <nova/Unicode.hpp>

#include <algorithm>

namespace nova {

namespace {

const char32_t kReplacement = 0xFFFD;

// ek codepoint decode karo. valid = false -> caller ek byte aage badhe.
struct Decoded {
    char32_t cp;
    std::size_t length;
    bool valid;
};

Decoded decodeAt(const std::string& text, std::size_t i)
{
    const unsigned char b0 = static_cast<unsigned char>(text[i]);
    if (b0 < 0x80) return Decoded{static_cast<char32_t>(b0), 1, true};

    std::size_t need = 0;
    char32_t cp = 0;
    unsigned char lo = 0x80;
    unsigned char hi = 0xBF;

    if (b0 >= 0xC2 && b0 <= 0xDF) {
        need = 1;
        cp = static_cast<char32_t>(b0 & 0x1Fu);
    } else if (b0 >= 0xE0 && b0 <= 0xEF) {
        need = 2;
        cp = static_cast<char32_t>(b0 & 0x0Fu);
        if (b0 == 0xE0) lo = 0xA0;        // overlong se bachao
        if (b0 == 0xED) hi = 0x9F;        // surrogates se bachao
    } else if (b0 >= 0xF0 && b0 <= 0xF4) {
        need = 3;
        cp = static_cast<char32_t>(b0 & 0x07u);
        if (b0 == 0xF0) lo = 0x90;        // overlong se bachao
        if (b0 == 0xF4) hi = 0x8F;        // U+10FFFF ke aage nahi
    } else {
        return Decoded{kReplacement, 1, false};
    }

    // bytes kam pad gaye
    if (i + need >= text.size()) return Decoded{kReplacement, 1, false};

    for (std::size_t k = 1; k <= need; ++k) {
        const unsigned char b = static_cast<unsigned char>(text[i + k]);
        const unsigned char lowLimit = (k == 1) ? lo : 0x80;
        const unsigned char highLimit = (k == 1) ? hi : 0xBF;
        if (b < lowLimit || b > highLimit) return Decoded{kReplacement, 1, false};
        cp = (cp << 6) | static_cast<char32_t>(b & 0x3Fu);
    }
    return Decoded{cp, need + 1, true};
}

void appendEncoded(std::string& out, char32_t cp)
{
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// lowercase mapping (ASCII + Latin-1 + Latin Extended-A ka basic part)
char32_t lowerCp(char32_t cp)
{
    if (cp >= 'A' && cp <= 'Z') return cp + 32;
    if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) return cp + 32;      // À..Þ
    if (cp >= 0x100 && cp <= 0x137) return (cp % 2 == 0) ? cp + 1 : cp;
    if (cp >= 0x139 && cp <= 0x148) return (cp % 2 == 1) ? cp + 1 : cp;
    if (cp >= 0x14A && cp <= 0x177) return (cp % 2 == 0) ? cp + 1 : cp;
    if (cp == 0x178) return 0xFF;                                    // Ÿ -> ÿ
    if (cp >= 0x179 && cp <= 0x17E) return (cp % 2 == 1) ? cp + 1 : cp;
    if (cp >= 0x391 && cp <= 0x3A9 && cp != 0x3A2) return cp + 32;   // Greek basic
    if (cp >= 0x410 && cp <= 0x42F) return cp + 32;                  // Cyrillic basic
    return cp;
}

char32_t upperCp(char32_t cp)
{
    if (cp >= 'a' && cp <= 'z') return cp - 32;
    if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) return cp - 32;      // à..þ
    if (cp == 0xFF) return 0x178;
    if (cp >= 0x101 && cp <= 0x138) return (cp % 2 == 1) ? cp - 1 : cp;
    if (cp >= 0x13A && cp <= 0x149) return (cp % 2 == 0) ? cp - 1 : cp;
    if (cp >= 0x14B && cp <= 0x178) return (cp % 2 == 1) ? cp - 1 : cp;
    if (cp >= 0x17A && cp <= 0x17F) return (cp % 2 == 0) ? cp - 1 : cp;
    if (cp >= 0x3B1 && cp <= 0x3C9 && cp != 0x3C2) return cp - 32;
    if (cp == 0x3C2) return 0x3A3;                                   // final sigma
    if (cp >= 0x430 && cp <= 0x44F) return cp - 32;
    return cp;
}

// combining marks — ek simple range list (poora UCD nahi)
struct Range {
    char32_t lo;
    char32_t hi;
};

const Range kCombining[] = {
    {0x0300, 0x036F}, {0x0483, 0x0489}, {0x0591, 0x05BD}, {0x05BF, 0x05BF},
    {0x05C1, 0x05C2}, {0x05C4, 0x05C5}, {0x05C7, 0x05C7},
    {0x0610, 0x061A}, {0x064B, 0x065F}, {0x0670, 0x0670}, {0x06D6, 0x06DC},
    {0x06DF, 0x06E4}, {0x06E7, 0x06E8}, {0x06EA, 0x06ED},
    // Indic: signs + matras + virama + anusvara/visarga (har script block me)
    {0x0900, 0x0903}, {0x093A, 0x094F}, {0x0951, 0x0957}, {0x0962, 0x0963},
    {0x0981, 0x0983}, {0x09BC, 0x09BC}, {0x09BE, 0x09CD}, {0x09D7, 0x09D7},
    {0x09E2, 0x09E3},
    {0x0A01, 0x0A03}, {0x0A3C, 0x0A3C}, {0x0A3E, 0x0A4D}, {0x0A51, 0x0A51},
    {0x0A70, 0x0A71}, {0x0A75, 0x0A75},
    {0x0A81, 0x0A83}, {0x0ABC, 0x0ABC}, {0x0ABE, 0x0ACD}, {0x0AE2, 0x0AE3},
    {0x0B01, 0x0B03}, {0x0B3C, 0x0B3C}, {0x0B3E, 0x0B4D}, {0x0B56, 0x0B57},
    {0x0B62, 0x0B63},
    {0x0B82, 0x0B82}, {0x0BBE, 0x0BCD}, {0x0BD7, 0x0BD7},
    {0x0C00, 0x0C04}, {0x0C3E, 0x0C4D}, {0x0C55, 0x0C56}, {0x0C62, 0x0C63},
    {0x0C81, 0x0C83}, {0x0CBC, 0x0CBC}, {0x0CBE, 0x0CCD}, {0x0CD5, 0x0CD6},
    {0x0CE2, 0x0CE3},
    {0x0D00, 0x0D03}, {0x0D3E, 0x0D4D}, {0x0D57, 0x0D57}, {0x0D62, 0x0D63},
    {0x0D82, 0x0D83},
    {0x0E31, 0x0E31}, {0x0E34, 0x0E3A}, {0x0E47, 0x0E4E},
    {0x1AB0, 0x1AFF}, {0x1DC0, 0x1DFF}, {0x20D0, 0x20F0},
    {0xFE00, 0xFE0F}, {0xFE20, 0xFE2F}, {0x200D, 0x200D},
};

bool inRanges(const Range* table, std::size_t count, char32_t cp)
{
    for (std::size_t i = 0; i < count; ++i) {
        if (cp >= table[i].lo && cp <= table[i].hi) return true;
    }
    return false;
}

// Latin accent -> base ASCII
struct Fold {
    char32_t cp;
    char ascii;
};

const Fold kDiacritics[] = {
    {0xC0, 'A'}, {0xC1, 'A'}, {0xC2, 'A'}, {0xC3, 'A'}, {0xC4, 'A'}, {0xC5, 'A'},
    {0xC6, 'A'}, {0xC7, 'C'}, {0xC8, 'E'}, {0xC9, 'E'}, {0xCA, 'E'}, {0xCB, 'E'},
    {0xCC, 'I'}, {0xCD, 'I'}, {0xCE, 'I'}, {0xCF, 'I'}, {0xD0, 'D'}, {0xD1, 'N'},
    {0xD2, 'O'}, {0xD3, 'O'}, {0xD4, 'O'}, {0xD5, 'O'}, {0xD6, 'O'}, {0xD8, 'O'},
    {0xD9, 'U'}, {0xDA, 'U'}, {0xDB, 'U'}, {0xDC, 'U'}, {0xDD, 'Y'}, {0xDE, 'T'},
    {0xDF, 's'},
    {0xE0, 'a'}, {0xE1, 'a'}, {0xE2, 'a'}, {0xE3, 'a'}, {0xE4, 'a'}, {0xE5, 'a'},
    {0xE6, 'a'}, {0xE7, 'c'}, {0xE8, 'e'}, {0xE9, 'e'}, {0xEA, 'e'}, {0xEB, 'e'},
    {0xEC, 'i'}, {0xED, 'i'}, {0xEE, 'i'}, {0xEF, 'i'}, {0xF0, 'd'}, {0xF1, 'n'},
    {0xF2, 'o'}, {0xF3, 'o'}, {0xF4, 'o'}, {0xF5, 'o'}, {0xF6, 'o'}, {0xF8, 'o'},
    {0xF9, 'u'}, {0xFA, 'u'}, {0xFB, 'u'}, {0xFC, 'u'}, {0xFD, 'y'}, {0xFE, 't'},
    {0xFF, 'y'},
    // Latin Extended-A (aam akshar)
    {0x100, 'A'}, {0x101, 'a'}, {0x102, 'A'}, {0x103, 'a'}, {0x104, 'A'}, {0x105, 'a'},
    {0x106, 'C'}, {0x107, 'c'}, {0x108, 'C'}, {0x109, 'c'}, {0x10A, 'C'}, {0x10B, 'c'},
    {0x10C, 'C'}, {0x10D, 'c'}, {0x10E, 'D'}, {0x10F, 'd'}, {0x110, 'D'}, {0x111, 'd'},
    {0x112, 'E'}, {0x113, 'e'}, {0x114, 'E'}, {0x115, 'e'}, {0x116, 'E'}, {0x117, 'e'},
    {0x118, 'E'}, {0x119, 'e'}, {0x11A, 'E'}, {0x11B, 'e'}, {0x11C, 'G'}, {0x11D, 'g'},
    {0x11E, 'G'}, {0x11F, 'g'}, {0x120, 'G'}, {0x121, 'g'}, {0x122, 'G'}, {0x123, 'g'},
    {0x124, 'H'}, {0x125, 'h'}, {0x126, 'H'}, {0x127, 'h'}, {0x128, 'I'}, {0x129, 'i'},
    {0x12A, 'I'}, {0x12B, 'i'}, {0x12C, 'I'}, {0x12D, 'i'}, {0x12E, 'I'}, {0x12F, 'i'},
    {0x130, 'I'}, {0x131, 'i'}, {0x132, 'I'}, {0x133, 'i'}, {0x134, 'J'}, {0x135, 'j'},
    {0x136, 'K'}, {0x137, 'k'}, {0x138, 'k'}, {0x139, 'L'}, {0x13A, 'l'}, {0x13B, 'L'},
    {0x13C, 'l'}, {0x13D, 'L'}, {0x13E, 'l'}, {0x13F, 'L'}, {0x140, 'l'}, {0x141, 'L'},
    {0x142, 'l'}, {0x143, 'N'}, {0x144, 'n'}, {0x145, 'N'}, {0x146, 'n'}, {0x147, 'N'},
    {0x148, 'n'}, {0x14A, 'N'}, {0x14B, 'n'}, {0x14C, 'O'}, {0x14D, 'o'}, {0x14E, 'O'},
    {0x14F, 'o'}, {0x150, 'O'}, {0x151, 'o'}, {0x152, 'O'}, {0x153, 'o'}, {0x154, 'R'},
    {0x155, 'r'}, {0x156, 'R'}, {0x157, 'r'}, {0x158, 'R'}, {0x159, 'r'}, {0x15A, 'S'},
    {0x15B, 's'}, {0x15C, 'S'}, {0x15D, 's'}, {0x15E, 'S'}, {0x15F, 's'}, {0x160, 'S'},
    {0x161, 's'}, {0x162, 'T'}, {0x163, 't'}, {0x164, 'T'}, {0x165, 't'}, {0x166, 'T'},
    {0x167, 't'}, {0x168, 'U'}, {0x169, 'u'}, {0x16A, 'U'}, {0x16B, 'u'}, {0x16C, 'U'},
    {0x16D, 'u'}, {0x16E, 'U'}, {0x16F, 'u'}, {0x170, 'U'}, {0x171, 'u'}, {0x172, 'U'},
    {0x173, 'u'}, {0x174, 'W'}, {0x175, 'w'}, {0x176, 'Y'}, {0x177, 'y'}, {0x178, 'Y'},
    {0x179, 'Z'}, {0x17A, 'z'}, {0x17B, 'Z'}, {0x17C, 'z'}, {0x17D, 'Z'}, {0x17E, 'z'},
    {0x17F, 's'},
};

} // namespace

std::vector<char32_t> Unicode::codepoints(const std::string& text)
{
    std::vector<char32_t> out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const Decoded d = decodeAt(text, i);
        out.push_back(d.cp);
        i += d.length;
    }
    return out;
}

std::size_t Unicode::length(const std::string& text)
{
    std::size_t count = 0;
    std::size_t i = 0;
    while (i < text.size()) {
        i += decodeAt(text, i).length;
        ++count;
    }
    return count;
}

std::size_t Unicode::codepointLength(const std::string& text)
{
    return length(text);
}

std::string Unicode::substr(const std::string& text, std::size_t startCodepoint, std::size_t count)
{
    std::string out;
    std::size_t index = 0;
    std::size_t taken = 0;
    std::size_t i = 0;
    while (i < text.size()) {
        const Decoded d = decodeAt(text, i);
        if (index >= startCodepoint) {
            if (count != npos && taken >= count) break;
            out.append(text, i, d.length);
            ++taken;
        }
        i += d.length;
        ++index;
    }
    return out;
}

std::string Unicode::encode(char32_t cp)
{
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = kReplacement;
    std::string out;
    appendEncoded(out, cp);
    return out;
}

bool Unicode::isValidUtf8(const std::string& text)
{
    std::size_t i = 0;
    while (i < text.size()) {
        const Decoded d = decodeAt(text, i);
        if (!d.valid) return false;
        i += d.length;
    }
    return true;
}

std::string Unicode::replaceInvalid(const std::string& text, const std::string& replacement)
{
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const Decoded d = decodeAt(text, i);
        if (d.valid) {
            out.append(text, i, d.length);
        } else {
            out += replacement;
        }
        i += d.length;
    }
    return out;
}

std::string Unicode::toLower(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const Decoded d = decodeAt(text, i);
        appendEncoded(out, d.valid ? lowerCp(d.cp) : d.cp);
        i += d.length;
    }
    return out;
}

std::string Unicode::toUpper(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const Decoded d = decodeAt(text, i);
        appendEncoded(out, d.valid ? upperCp(d.cp) : d.cp);
        i += d.length;
    }
    return out;
}

std::string Unicode::caseFold(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const Decoded d = decodeAt(text, i);
        i += d.length;
        if (!d.valid) {
            appendEncoded(out, d.cp);
            continue;
        }
        char32_t cp = lowerCp(d.cp);
        if (cp == 0xDF) {              // ß -> ss
            out += "ss";
        } else if (cp == 0x130) {      // İ -> i
            out += 'i';
        } else if (cp == 0x3C2) {      // final sigma -> sigma
            appendEncoded(out, 0x3C3);
        } else {
            appendEncoded(out, cp);
        }
    }
    return out;
}

bool Unicode::isCombiningMark(char32_t cp)
{
    return inRanges(kCombining, sizeof(kCombining) / sizeof(kCombining[0]), cp);
}

std::vector<std::string> Unicode::graphemes(const std::string& text)
{
    std::vector<std::string> out;
    std::size_t i = 0;
    while (i < text.size()) {
        const Decoded d = decodeAt(text, i);
        const bool joining = d.valid && isCombiningMark(d.cp) && !out.empty();
        if (joining) {
            out.back().append(text, i, d.length);
        } else {
            out.push_back(text.substr(i, d.length));
        }
        i += d.length;
    }
    return out;
}

std::size_t Unicode::graphemeLength(const std::string& text)
{
    return graphemes(text).size();
}

std::size_t Unicode::codepointWidth(char32_t cp)
{
    if (cp == 0) return 0;
    if (cp < 0x20 || (cp >= 0x7F && cp < 0xA0)) return 0;      // control
    if (cp >= 0x200B && cp <= 0x200F) return 0;                 // zero width
    if (cp == 0xFEFF) return 0;
    if (isCombiningMark(cp)) return 0;

    // East Asian wide / fullwidth (CJK, Hangul, emoji ka bada hissa)
    if (cp >= 0x1100 && cp <= 0x115F) return 2;
    if (cp >= 0x2E80 && cp <= 0xA4CF && cp != 0x303F) return 2;
    if (cp >= 0xAC00 && cp <= 0xD7A3) return 2;
    if (cp >= 0xF900 && cp <= 0xFAFF) return 2;
    if (cp >= 0xFE30 && cp <= 0xFE6F) return 2;
    if (cp >= 0xFF00 && cp <= 0xFF60) return 2;
    if (cp >= 0xFFE0 && cp <= 0xFFE6) return 2;
    if (cp >= 0x1F300 && cp <= 0x1FAFF) return 2;
    if (cp >= 0x20000 && cp <= 0x3FFFD) return 2;
    return 1;
}

std::size_t Unicode::width(const std::string& text)
{
    std::size_t total = 0;
    std::size_t i = 0;
    while (i < text.size()) {
        const Decoded d = decodeAt(text, i);
        total += codepointWidth(d.cp);
        i += d.length;
    }
    return total;
}

std::string Unicode::stripDiacritics(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const Decoded d = decodeAt(text, i);
        i += d.length;
        if (!d.valid) {
            appendEncoded(out, d.cp);
            continue;
        }
        bool mapped = false;
        for (const Fold& f : kDiacritics) {
            if (f.cp == d.cp) {
                out += f.ascii;
                mapped = true;
                break;
            }
        }
        if (!mapped) appendEncoded(out, d.cp);
    }
    return out;
}

} // namespace nova
