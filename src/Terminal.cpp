#include <nova/Terminal.hpp>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iostream>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace nova {
namespace Terminal {

namespace {

// -1 = auto detect, 0 = forced off, 1 = forced on.
int g_colorForce = -1;

// Ek codepoint ko UTF-8 me (source file me non-ASCII byte likhne se bachte hain —
// MSVC ki default codepage par wo mangle ho jaate hain).
std::string u8(unsigned int cp)
{
    std::string out;
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
    return out;
}

// ANSI escape sequence ka end (i ESC par hai). Escape na ho to i + 1.
std::size_t ansiSequenceEnd(const std::string& s, std::size_t i)
{
    const std::size_t n = s.size();
    if (i + 1 >= n) {
        return n;
    }
    const char kind = s[i + 1];
    if (kind == '[') {
        // CSI: 0x40..0x7E tak (final byte)
        std::size_t j = i + 2;
        while (j < n) {
            const unsigned char c = static_cast<unsigned char>(s[j]);
            if (c >= 0x40 && c <= 0x7E) {
                return j + 1;
            }
            ++j;
        }
        return n;
    }
    if (kind == ']' || kind == 'P' || kind == 'X' || kind == '^' || kind == '_') {
        // OSC / DCS / SOS / PM / APC: BEL ya ESC '\' tak
        std::size_t j = i + 2;
        while (j < n) {
            if (s[j] == '\x07') {
                return j + 1;
            }
            if (s[j] == '\x1b' && j + 1 < n && s[j + 1] == '\\') {
                return j + 2;
            }
            ++j;
        }
        return n;
    }
    return i + 2;
}

// UTF-8 codepoint decode; len = kitne bytes khaye.
unsigned int decodeUtf8(const std::string& s, std::size_t i, std::size_t& len)
{
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) {
        len = 1;
        return c;
    }
    if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
        len = 2;
        return static_cast<unsigned int>(((c & 0x1F) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3F));
    }
    if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
        len = 3;
        return static_cast<unsigned int>(((c & 0x0F) << 12) |
                                         ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 6) |
                                         (static_cast<unsigned char>(s[i + 2]) & 0x3F));
    }
    if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
        len = 4;
        return static_cast<unsigned int>(((c & 0x07) << 18) |
                                         ((static_cast<unsigned char>(s[i + 1]) & 0x3F) << 12) |
                                         ((static_cast<unsigned char>(s[i + 2]) & 0x3F) << 6) |
                                         (static_cast<unsigned char>(s[i + 3]) & 0x3F));
    }
    len = 1;
    return c;
}

// Terminal me kitne columns: CJK wide = 2, combining = 0, control = 0.
std::size_t codepointWidth(unsigned int cp)
{
    if (cp == 0) {
        return 0;
    }
    if (cp < 32 || (cp >= 0x7F && cp < 0xA0)) {
        return 0;
    }
    if (cp >= 0x0300 && cp <= 0x036F) {
        return 0;   // combining marks
    }
    if (cp >= 0x200B && cp <= 0x200F) {
        return 0;   // zero width
    }
    const bool wide = (cp >= 0x1100 && cp <= 0x115F) || (cp >= 0x2E80 && cp <= 0x303E) ||
                      (cp >= 0x3041 && cp <= 0x33FF) || (cp >= 0x3400 && cp <= 0x4DBF) ||
                      (cp >= 0x4E00 && cp <= 0xA4CF) || (cp >= 0xAC00 && cp <= 0xD7A3) ||
                      (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFE30 && cp <= 0xFE6F) ||
                      (cp >= 0xFF00 && cp <= 0xFF60) || (cp >= 0xFFE0 && cp <= 0xFFE6) ||
                      (cp >= 0x1F300 && cp <= 0x1FAFF) || (cp >= 0x20000 && cp <= 0x3FFFD);
    return wide ? 2 : 1;
}

std::string repeat(const std::string& s, std::size_t n)
{
    std::string out;
    out.reserve(s.size() * n);
    for (std::size_t i = 0; i < n; ++i) {
        out += s;
    }
    return out;
}

struct BorderChars {
    std::string h;
    std::string v;
    std::string tl;
    std::string tr;
    std::string bl;
    std::string br;
    std::string tj;      // top junction (header ke neeche)
    std::string bj;      // bottom junction
    std::string lj;      // left junction
    std::string rj;      // right junction
    std::string cross;   // beech ka junction
};

BorderChars tableChars(Table::Border b)
{
    BorderChars c;
    switch (b) {
        case Table::Border::Ascii:
            c = {"-", "|", "+", "+", "+", "+", "+", "+", "+", "+", "+"};
            break;
        case Table::Border::Single:
            c = {u8(0x2500), u8(0x2502), u8(0x250C), u8(0x2510), u8(0x2514), u8(0x2518),
                 u8(0x252C), u8(0x2534), u8(0x251C), u8(0x2524), u8(0x253C)};
            break;
        case Table::Border::Double:
            c = {u8(0x2550), u8(0x2551), u8(0x2554), u8(0x2557), u8(0x255A), u8(0x255D),
                 u8(0x2566), u8(0x2569), u8(0x2560), u8(0x2563), u8(0x256C)};
            break;
        case Table::Border::Rounded:
            c = {u8(0x2500), u8(0x2502), u8(0x256D), u8(0x256E), u8(0x2570), u8(0x256F),
                 u8(0x252C), u8(0x2534), u8(0x251C), u8(0x2524), u8(0x253C)};
            break;
        case Table::Border::None:
        default:
            c = {"", "", "", "", "", "", "", "", "", "", ""};
            break;
    }
    return c;
}

BorderChars boxChars(Box::Border b)
{
    switch (b) {
        case Box::Border::Ascii:
            return {"-", "|", "+", "+", "+", "+", "+", "+", "+", "+", "+"};
        case Box::Border::Double:
            return {u8(0x2550), u8(0x2551), u8(0x2554), u8(0x2557), u8(0x255A), u8(0x255D),
                    u8(0x2566), u8(0x2569), u8(0x2560), u8(0x2563), u8(0x256C)};
        case Box::Border::Rounded:
            return {u8(0x2500), u8(0x2502), u8(0x256D), u8(0x256E), u8(0x2570), u8(0x256F),
                    u8(0x252C), u8(0x2534), u8(0x251C), u8(0x2524), u8(0x253C)};
        case Box::Border::Single:
        default:
            return {u8(0x2500), u8(0x2502), u8(0x250C), u8(0x2510), u8(0x2514), u8(0x2518),
                    u8(0x252C), u8(0x2534), u8(0x251C), u8(0x2524), u8(0x253C)};
    }
}

std::string alignCell(const std::string& text, std::size_t width, Table::Align align)
{
    switch (align) {
        case Table::Align::Right:
            return padLeft(text, width);
        case Table::Align::Center:
            return padCenter(text, width);
        case Table::Align::Left:
        default:
            return padRight(text, width);
    }
}

} // namespace

// ------------------------------------------------------------
//  Style / colour
// ------------------------------------------------------------

const char* styleCode(Style style)
{
    switch (style) {
        case Style::Reset:         return "\x1b[0m";
        case Style::Bold:          return "\x1b[1m";
        case Style::Dim:           return "\x1b[2m";
        case Style::Italic:        return "\x1b[3m";
        case Style::Underline:     return "\x1b[4m";
        case Style::Blink:         return "\x1b[5m";
        case Style::Reverse:       return "\x1b[7m";
        case Style::Hidden:        return "\x1b[8m";
        case Style::Strikethrough: return "\x1b[9m";
    }
    return "";
}

const char* colorCode(Color color)
{
    switch (color) {
        case Color::Black:         return "\x1b[30m";
        case Color::Red:           return "\x1b[31m";
        case Color::Green:         return "\x1b[32m";
        case Color::Yellow:        return "\x1b[33m";
        case Color::Blue:          return "\x1b[34m";
        case Color::Magenta:       return "\x1b[35m";
        case Color::Cyan:          return "\x1b[36m";
        case Color::White:         return "\x1b[37m";
        case Color::BrightBlack:   return "\x1b[90m";
        case Color::BrightRed:     return "\x1b[91m";
        case Color::BrightGreen:   return "\x1b[92m";
        case Color::BrightYellow:  return "\x1b[93m";
        case Color::BrightBlue:    return "\x1b[94m";
        case Color::BrightMagenta: return "\x1b[95m";
        case Color::BrightCyan:    return "\x1b[96m";
        case Color::BrightWhite:   return "\x1b[97m";
        case Color::Default:
        default:                   return "";
    }
}

const char* bgColorCode(Color color)
{
    switch (color) {
        case Color::Black:         return "\x1b[40m";
        case Color::Red:           return "\x1b[41m";
        case Color::Green:         return "\x1b[42m";
        case Color::Yellow:        return "\x1b[43m";
        case Color::Blue:          return "\x1b[44m";
        case Color::Magenta:       return "\x1b[45m";
        case Color::Cyan:          return "\x1b[46m";
        case Color::White:         return "\x1b[47m";
        case Color::BrightBlack:   return "\x1b[100m";
        case Color::BrightRed:     return "\x1b[101m";
        case Color::BrightGreen:   return "\x1b[102m";
        case Color::BrightYellow:  return "\x1b[103m";
        case Color::BrightBlue:    return "\x1b[104m";
        case Color::BrightMagenta: return "\x1b[105m";
        case Color::BrightCyan:    return "\x1b[106m";
        case Color::BrightWhite:   return "\x1b[107m";
        case Color::Default:
        default:                   return "";
    }
}

std::string reset()
{
    return "\x1b[0m";
}

std::string styled(const std::string& text, Style style)
{
    const char* code = styleCode(style);
    if (code[0] == '\0') {
        return text;
    }
    return std::string(code) + text + "\x1b[0m";
}

std::string paint(const std::string& text, Color fg, Color bg)
{
    std::string code;
    const char* f = colorCode(fg);
    const char* b = bgColorCode(bg);
    if (f[0] != '\0' || b[0] != '\0') {
        code = "\x1b[";
        if (f[0] != '\0') {
            code += f + 2;           // "\x1b[" hata ke
            code.pop_back();         // 'm' hata ke
        }
        if (b[0] != '\0') {
            if (f[0] != '\0') {
                code += ";";
            }
            code += b + 2;
            code.pop_back();
        }
        code += "m";
    }
    if (code.empty()) {
        return text;
    }
    return code + text + "\x1b[0m";
}

std::string fg256(const std::string& text, int index)
{
    if (index < 0) {
        index = 0;
    }
    if (index > 255) {
        index = 255;
    }
    return "\x1b[38;5;" + std::to_string(index) + "m" + text + "\x1b[0m";
}

std::string bg256(const std::string& text, int index)
{
    if (index < 0) {
        index = 0;
    }
    if (index > 255) {
        index = 255;
    }
    return "\x1b[48;5;" + std::to_string(index) + "m" + text + "\x1b[0m";
}

std::string fgRgb(const std::string& text, Rgb color)
{
    return "\x1b[38;2;" + std::to_string(color.r) + ";" + std::to_string(color.g) + ";" +
           std::to_string(color.b) + "m" + text + "\x1b[0m";
}

std::string bgRgb(const std::string& text, Rgb color)
{
    return "\x1b[48;2;" + std::to_string(color.r) + ";" + std::to_string(color.g) + ";" +
           std::to_string(color.b) + "m" + text + "\x1b[0m";
}

std::string bold(const std::string& text) { return styled(text, Style::Bold); }
std::string dim(const std::string& text) { return styled(text, Style::Dim); }
std::string underline(const std::string& text) { return styled(text, Style::Underline); }
std::string red(const std::string& text) { return paint(text, Color::Red); }
std::string green(const std::string& text) { return paint(text, Color::Green); }
std::string yellow(const std::string& text) { return paint(text, Color::Yellow); }
std::string blue(const std::string& text) { return paint(text, Color::Blue); }
std::string magenta(const std::string& text) { return paint(text, Color::Magenta); }
std::string cyan(const std::string& text) { return paint(text, Color::Cyan); }

// ------------------------------------------------------------
//  Cursor / screen
// ------------------------------------------------------------

std::string cursorUp(int n)          { return "\x1b[" + std::to_string(n < 1 ? 1 : n) + "A"; }
std::string cursorDown(int n)        { return "\x1b[" + std::to_string(n < 1 ? 1 : n) + "B"; }
std::string cursorForward(int n)     { return "\x1b[" + std::to_string(n < 1 ? 1 : n) + "C"; }
std::string cursorBack(int n)        { return "\x1b[" + std::to_string(n < 1 ? 1 : n) + "D"; }
std::string cursorNextLine(int n)    { return "\x1b[" + std::to_string(n < 1 ? 1 : n) + "E"; }
std::string cursorPrevLine(int n)    { return "\x1b[" + std::to_string(n < 1 ? 1 : n) + "F"; }
std::string cursorToColumn(int col)  { return "\x1b[" + std::to_string(col < 1 ? 1 : col) + "G"; }
std::string cursorTo(int col, int row)
{
    const int c = col < 1 ? 1 : col;
    const int r = row < 1 ? 1 : row;
    return "\x1b[" + std::to_string(r) + ";" + std::to_string(c) + "H";
}
std::string cursorHome()        { return "\x1b[H"; }
std::string cursorHide()        { return "\x1b[?25l"; }
std::string cursorShow()        { return "\x1b[?25h"; }
std::string saveCursor()        { return "\x1b[s"; }
std::string restoreCursor()     { return "\x1b[u"; }
std::string clearScreen()       { return "\x1b[2J"; }
std::string clearLine()         { return "\x1b[2K"; }
std::string clearToEndOfLine()  { return "\x1b[K"; }
std::string clearToStartOfLine(){ return "\x1b[1K"; }
std::string clearToEndOfScreen(){ return "\x1b[J"; }
std::string clearToStartOfScreen(){ return "\x1b[1J"; }
std::string scrollUp(int n)     { return "\x1b[" + std::to_string(n < 1 ? 1 : n) + "S"; }
std::string scrollDown(int n)   { return "\x1b[" + std::to_string(n < 1 ? 1 : n) + "T"; }
std::string beep()              { return "\x07"; }

// ------------------------------------------------------------
//  Width helpers
// ------------------------------------------------------------

std::string stripAnsi(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        if (text[i] == '\x1b' && i + 1 < text.size()) {
            i = ansiSequenceEnd(text, i);
            continue;
        }
        out.push_back(text[i]);
        ++i;
    }
    return out;
}

std::size_t visibleWidth(const std::string& text)
{
    std::size_t width = 0;
    for (std::size_t i = 0; i < text.size();) {
        if (text[i] == '\x1b' && i + 1 < text.size()) {
            i = ansiSequenceEnd(text, i);
            continue;
        }
        std::size_t len = 1;
        const unsigned int cp = decodeUtf8(text, i, len);
        width += codepointWidth(cp);
        i += len;
    }
    return width;
}

std::string truncateVisible(const std::string& text, std::size_t width, const std::string& ellipsis)
{
    if (visibleWidth(text) <= width) {
        return text;
    }
    std::size_t ellipsisWidth = visibleWidth(ellipsis);
    std::string suffix = ellipsis;
    if (ellipsisWidth > width) {
        suffix.clear();
        ellipsisWidth = 0;
    }
    const std::size_t keep = width - ellipsisWidth;

    std::string out;
    std::size_t used = 0;
    bool sawAnsi = false;
    for (std::size_t i = 0; i < text.size();) {
        if (text[i] == '\x1b' && i + 1 < text.size()) {
            const std::size_t end = ansiSequenceEnd(text, i);
            out.append(text, i, end - i);
            sawAnsi = true;
            i = end;
            continue;
        }
        std::size_t len = 1;
        const unsigned int cp = decodeUtf8(text, i, len);
        const std::size_t cw = codepointWidth(cp);
        if (used + cw > keep) {
            break;
        }
        out.append(text, i, len);
        used += cw;
        i += len;
    }
    out += suffix;
    if (sawAnsi) {
        out += "\x1b[0m";
    }
    return out;
}

std::string padRight(const std::string& text, std::size_t width, char fill)
{
    const std::size_t w = visibleWidth(text);
    if (w >= width) {
        return text;
    }
    return text + std::string(width - w, fill);
}

std::string padLeft(const std::string& text, std::size_t width, char fill)
{
    const std::size_t w = visibleWidth(text);
    if (w >= width) {
        return text;
    }
    return std::string(width - w, fill) + text;
}

std::string padCenter(const std::string& text, std::size_t width, char fill)
{
    const std::size_t w = visibleWidth(text);
    if (w >= width) {
        return text;
    }
    const std::size_t total = width - w;
    const std::size_t left = total / 2;
    const std::size_t right = total - left;
    return std::string(left, fill) + text + std::string(right, fill);
}

// ------------------------------------------------------------
//  Capability detection
// ------------------------------------------------------------

bool supportsAnsi()
{
    const char* term = std::getenv("TERM");
    if (term != nullptr && std::strcmp(term, "dumb") == 0) {
        return false;
    }
#if defined(_WIN32)
    HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);
    if (handle == nullptr || handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD mode = 0;
    if (!GetConsoleMode(handle, &mode)) {
        return false;      // pipe / file — koi ANSI nahi
    }
    // VT processing on kar do (Windows 10+ par chalta hai, purane par ignore).
    SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    return true;
#else
    return isatty(STDOUT_FILENO) != 0;
#endif
}

bool supportsColor()
{
    if (g_colorForce >= 0) {
        return g_colorForce == 1;
    }
    const char* noColor = std::getenv("NO_COLOR");
    if (noColor != nullptr && noColor[0] != '\0') {
        return false;      // NO_COLOR spec: koi bhi non-empty value = colour off
    }
    const char* force = std::getenv("CLICOLOR_FORCE");
    if (force != nullptr && force[0] != '\0' && std::strcmp(force, "0") != 0) {
        return true;
    }
    const char* term = std::getenv("TERM");
    if (term != nullptr && std::strcmp(term, "dumb") == 0) {
        return false;
    }
    if (!supportsAnsi()) {
        return false;
    }
#if defined(_WIN32)
    const char* wt = std::getenv("WT_SESSION");
    if (wt != nullptr && wt[0] != '\0') {
        return true;
    }
    const char* colorTerm = std::getenv("COLORTERM");
    if (colorTerm != nullptr && colorTerm[0] != '\0') {
        return true;
    }
    // Windows console handle mila (supportsAnsi ne VT on kar diya) — colour haan.
    return true;
#else
    if (term != nullptr && term[0] != '\0') {
        return true;
    }
    const char* colorTerm = std::getenv("COLORTERM");
    return colorTerm != nullptr && colorTerm[0] != '\0';
#endif
}

void setColorEnabled(bool on)
{
    g_colorForce = on ? 1 : 0;
}

void setColorAuto()
{
    g_colorForce = -1;
}

bool colorForced()
{
    return g_colorForce >= 0;
}

bool colorEnabled()
{
    return supportsColor();
}

// ------------------------------------------------------------
//  Table
// ------------------------------------------------------------

Table& Table::setBorder(Border border)
{
    border_ = border;
    return *this;
}

Table& Table::setPadding(std::size_t spaces)
{
    padding_ = spaces;
    return *this;
}

Table& Table::setMinColumnWidth(std::size_t width)
{
    minWidth_ = width < 1 ? 1 : width;
    return *this;
}

Table& Table::setMaxWidth(std::size_t width)
{
    maxWidth_ = width;
    return *this;
}

Table& Table::setAlign(std::size_t column, Align align)
{
    if (aligns_.size() <= column) {
        aligns_.resize(column + 1, Align::Left);
    }
    aligns_[column] = align;
    return *this;
}

Table& Table::setHeader(const std::vector<std::string>& headers)
{
    header_ = headers;
    return *this;
}

Table& Table::addRow(const std::vector<std::string>& cells)
{
    rows_.push_back(cells);
    return *this;
}

Table& Table::clearRows()
{
    rows_.clear();
    return *this;
}

std::size_t Table::columnCount() const
{
    std::size_t n = header_.size();
    for (const auto& row : rows_) {
        n = std::max(n, row.size());
    }
    return n;
}

std::vector<std::size_t> Table::columnWidths() const
{
    const std::size_t cols = columnCount();
    std::vector<std::size_t> widths(cols, 0);
    for (std::size_t c = 0; c < cols; ++c) {
        if (c < header_.size()) {
            widths[c] = std::max(widths[c], visibleWidth(header_[c]));
        }
    }
    for (const auto& row : rows_) {
        for (std::size_t c = 0; c < cols && c < row.size(); ++c) {
            widths[c] = std::max(widths[c], visibleWidth(row[c]));
        }
    }
    for (std::size_t c = 0; c < cols; ++c) {
        if (widths[c] < minWidth_) {
            widths[c] = minWidth_;
        }
    }

    // maxWidth_ set hai to sabse chaudi column ko ek-ek karke chhota karo.
    if (maxWidth_ > 0 && cols > 0) {
        const bool bordered = border_ != Border::None;
        for (;;) {
            std::size_t total = cols * padding_ * 2;
            for (std::size_t c = 0; c < cols; ++c) {
                total += widths[c];
            }
            if (bordered) {
                total += cols + 1;
            } else if (cols > 1) {
                total += cols - 1;
            }
            if (total <= maxWidth_) {
                break;
            }
            std::size_t widest = 0;
            for (std::size_t c = 1; c < cols; ++c) {
                if (widths[c] > widths[widest]) {
                    widest = c;
                }
            }
            if (widths[widest] <= 1) {
                break;      // aur kam nahi ho sakta
            }
            widths[widest] -= 1;
        }
    }
    return widths;
}

std::string Table::render() const
{
    const std::size_t cols = columnCount();
    if (cols == 0) {
        return "";
    }
    const std::vector<std::size_t> widths = columnWidths();
    const BorderChars ch = tableChars(border_);
    const bool bordered = border_ != Border::None;
    const std::string pad(padding_, ' ');

    auto cellText = [&](const std::string& raw, std::size_t c) -> std::string {
        const Align align = c < aligns_.size() ? aligns_[c] : Align::Left;
        const std::string cut = truncateVisible(raw, widths[c], "");
        return alignCell(cut, widths[c], align);
    };

    auto borderLine = [&](const std::string& left, const std::string& mid, const std::string& right) -> std::string {
        std::string line = left;
        for (std::size_t c = 0; c < cols; ++c) {
            if (c > 0) {
                line += mid;
            }
            line += repeat(ch.h, widths[c] + padding_ * 2);
        }
        line += right;
        return line;
    };

    auto dataLine = [&](const std::vector<std::string>& cells) -> std::string {
        std::string line;
        if (bordered) {
            line += ch.v;
        }
        for (std::size_t c = 0; c < cols; ++c) {
            if (c > 0) {
                line += bordered ? ch.v : " ";
            }
            const std::string raw = c < cells.size() ? cells[c] : std::string();
            line += pad + cellText(raw, c) + pad;
        }
        if (bordered) {
            line += ch.v;
        }
        return line;
    };

    std::string out;
    if (bordered) {
        out += borderLine(ch.tl, ch.tj, ch.tr);
    }
    if (!header_.empty()) {
        if (!out.empty()) {
            out += "\n";
        }
        out += dataLine(header_);
        if (bordered) {
            out += "\n";
            out += borderLine(ch.lj, ch.cross, ch.rj);
        } else {
            // bina border: header ke neeche dashes
            std::string sep;
            for (std::size_t c = 0; c < cols; ++c) {
                if (c > 0) {
                    sep += " ";
                }
                sep += std::string(widths[c], '-');
            }
            out += "\n" + sep;
        }
    }
    for (const auto& row : rows_) {
        if (!out.empty()) {
            out += "\n";
        }
        out += dataLine(row);
    }
    if (bordered) {
        if (!out.empty()) {
            out += "\n";
        }
        out += borderLine(ch.bl, ch.bj, ch.br);
    }
    return out;
}

// ------------------------------------------------------------
//  Box
// ------------------------------------------------------------

Box::Box(const std::string& title, Border border)
    : title_(title), border_(border)
{
}

Box& Box::setTitle(const std::string& title)
{
    title_ = title;
    return *this;
}

Box& Box::setBorder(Border border)
{
    border_ = border;
    return *this;
}

Box& Box::setPadding(std::size_t spaces)
{
    padding_ = spaces;
    return *this;
}

Box& Box::setWidth(std::size_t totalWidth)
{
    width_ = totalWidth;
    return *this;
}

Box& Box::addLine(const std::string& line)
{
    lines_.push_back(line);
    return *this;
}

Box& Box::setText(const std::string& text)
{
    lines_.clear();
    std::string current;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\r') {
            continue;
        }
        if (c == '\n') {
            lines_.push_back(current);
            current.clear();
            continue;
        }
        current.push_back(c);
    }
    if (!current.empty() || lines_.empty()) {
        lines_.push_back(current);
    }
    return *this;
}

std::size_t Box::renderedWidth() const
{
    std::size_t content = 0;
    for (const auto& line : lines_) {
        content = std::max(content, visibleWidth(line));
    }
    if (!title_.empty()) {
        content = std::max(content, visibleWidth(title_) + 4);   // " title "
    }
    std::size_t total = content + padding_ * 2 + 2;               // 2 = dono borders
    if (width_ > total) {
        total = width_;
    }
    if (total < 2) {
        total = 2;
    }
    return total;
}

std::string Box::render() const
{
    const BorderChars ch = boxChars(border_);
    const std::size_t total = renderedWidth();
    const std::size_t between = total - 2;                 // borders ke beech ki width
    const std::size_t inner = between > padding_ * 2 ? between - padding_ * 2 : 0;
    const std::string pad(padding_, ' ');

    std::string out;

    // top border (title ke saath, agar aa jaaye)
    std::string titlePart;
    if (!title_.empty()) {
        std::size_t maxTitle = between > 5 ? between - 3 : 0;      // " h + ' ' + title + ' '"
        if (maxTitle > 0) {
            const std::string cut = truncateVisible(title_, maxTitle, "");
            titlePart = ch.h + " " + cut + " " + repeat(ch.h, maxTitle - visibleWidth(cut));
        }
    }
    if (titlePart.empty()) {
        out += ch.tl + repeat(ch.h, between) + ch.tr;
    } else {
        out += ch.tl + titlePart + ch.tr;
    }

    for (const auto& line : lines_) {
        out += "\n" + ch.v + pad + padRight(truncateVisible(line, inner, ""), inner) + pad + ch.v;
    }

    out += "\n" + ch.bl + repeat(ch.h, between) + ch.br;
    return out;
}

// ------------------------------------------------------------
//  Spinner
// ------------------------------------------------------------

namespace {

std::vector<std::string> spinnerFrames(Spinner::Frames frames)
{
    switch (frames) {
        case Spinner::Frames::Dots:
            return {".", "..", "..."};
        case Spinner::Frames::Braille:
            return {u8(0x280B), u8(0x2819), u8(0x2839), u8(0x2838), u8(0x283C),
                    u8(0x2834), u8(0x2826), u8(0x2827), u8(0x2807), u8(0x280F)};
        case Spinner::Frames::Ascii:
        default:
            return {"|", "/", "-", "\\"};
    }
}

} // namespace

Spinner::Spinner(std::string label, Frames frames)
    : label_(std::move(label)), frames_(frames)
{
}

Spinner& Spinner::setLabel(const std::string& label)
{
    label_ = label;
    return *this;
}

Spinner& Spinner::setFrames(Frames frames)
{
    frames_ = frames;
    frame_ = 0;
    return *this;
}

Spinner& Spinner::setColor(bool on)
{
    color_ = on;
    return *this;
}

std::size_t Spinner::frameCount() const
{
    return spinnerFrames(frames_).size();
}

std::string Spinner::frame() const
{
    const std::vector<std::string> frames = spinnerFrames(frames_);
    if (frames.empty()) {
        return "";
    }
    return frames[frame_ % frames.size()];
}

std::string Spinner::render() const
{
    const std::string glyph = frame();
    const std::string head = (color_ && supportsColor()) ? cyan(glyph) : glyph;
    if (label_.empty()) {
        return head;
    }
    return head + " " + label_;
}

std::string Spinner::renderLine() const
{
    return "\r" + render();
}

void Spinner::advance()
{
    const std::size_t n = frameCount();
    if (n > 0) {
        frame_ = (frame_ + 1) % n;
    }
}

void Spinner::start()
{
    running_ = true;
    std::cout << renderLine();
    std::cout.flush();
}

void Spinner::tick()
{
    advance();
    std::cout << renderLine();
    std::cout.flush();
}

void Spinner::stop(const std::string& finalMessage)
{
    running_ = false;
    std::cout << "\r" << clearToEndOfLine();
    if (!finalMessage.empty()) {
        std::cout << finalMessage;
    }
    std::cout << "\n";
    std::cout.flush();
}

} // namespace Terminal
} // namespace nova
