#pragma once

// ============================================================
//  <nova/Terminal.hpp> — ANSI terminal helpers (colour, cursor, table, box, spinner)
//
//  Sab kuch ek hi namespace me hai: nova::Terminal.
//
//      #include <nova/Terminal.hpp>
//
//      std::cout << nova::Terminal::paint("ok", nova::Terminal::Color::Green) << "\n";
//      std::cout << nova::Terminal::bold("Title") << "\n";
//
//      nova::Terminal::Table t;
//      t.setBorder(nova::Terminal::Table::Border::Rounded);
//      t.setHeader({"name", "status"});
//      t.addRow({"build", nova::Terminal::paint("pass", nova::Terminal::Color::Green)});
//      std::cout << t.render() << "\n";
//
//      nova::Terminal::Box box("Deploy");
//      box.setText("version 1.2.3\nregion: ap-south-1");
//      std::cout << box.render() << "\n";
//
//  NOTE: pipe (non-tty) me bhi sab functions chalte hain — bas
//  supportsColor() / supportsAnsi() false dete hain, aur tab
//  colour wale helpers bhi plain text dete hain.
//
//  Dhyan do: nova::Log.hpp me bhi ek `nova::Spinner` hai (Log namespace).
//  Ye wala `nova::Terminal::Spinner` hai — dono alag hain.
// ============================================================

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nova {
namespace Terminal {

// ------------------------------------------------------------
//  Style / colour
// ------------------------------------------------------------

enum class Style {
    Reset = 0,
    Bold,
    Dim,
    Italic,
    Underline,
    Blink,
    Reverse,
    Hidden,
    Strikethrough
};

enum class Color {
    Default = 0,
    Black,
    Red,
    Green,
    Yellow,
    Blue,
    Magenta,
    Cyan,
    White,
    BrightBlack,
    BrightRed,
    BrightGreen,
    BrightYellow,
    BrightBlue,
    BrightMagenta,
    BrightCyan,
    BrightWhite
};

struct Rgb {
    int r = 0;
    int g = 0;
    int b = 0;
};

// "\x1b[1m" jaisa code (hamesha non-null). Style::Reset -> "\x1b[0m".
const char* styleCode(Style style);
const char* colorCode(Color color);            // foreground
const char* bgColorCode(Color color);          // background

std::string reset();                                         // "\x1b[0m"
std::string styled(const std::string& text, Style style);    // <style>text<reset>
std::string paint(const std::string& text, Color fg, Color bg = Color::Default);
std::string fg256(const std::string& text, int index);       // 0..255
std::string bg256(const std::string& text, int index);
std::string fgRgb(const std::string& text, Rgb color);       // 24-bit
std::string bgRgb(const std::string& text, Rgb color);

// Chhote shortcuts
std::string bold(const std::string& text);
std::string dim(const std::string& text);
std::string underline(const std::string& text);
std::string red(const std::string& text);
std::string green(const std::string& text);
std::string yellow(const std::string& text);
std::string blue(const std::string& text);
std::string magenta(const std::string& text);
std::string cyan(const std::string& text);

// ------------------------------------------------------------
//  Cursor / screen control
// ------------------------------------------------------------

std::string cursorUp(int n = 1);
std::string cursorDown(int n = 1);
std::string cursorForward(int n = 1);
std::string cursorBack(int n = 1);
std::string cursorNextLine(int n = 1);
std::string cursorPrevLine(int n = 1);
std::string cursorTo(int column, int row);          // 1-based, dono
std::string cursorToColumn(int column);             // 1-based
std::string cursorHome();                           // 1,1
std::string cursorHide();
std::string cursorShow();
std::string saveCursor();
std::string restoreCursor();
std::string clearScreen();
std::string clearLine();
std::string clearToEndOfLine();
std::string clearToStartOfLine();
std::string clearToEndOfScreen();
std::string clearToStartOfScreen();
std::string scrollUp(int n = 1);
std::string scrollDown(int n = 1);
std::string beep();

// ------------------------------------------------------------
//  ANSI-aware text width
// ------------------------------------------------------------

// Saare escape sequences hata deta hai ("\x1b[31mred\x1b[0m" -> "red").
std::string stripAnsi(const std::string& text);

// Screen par kitne columns lagega (ANSI ignore, UTF-8 codepoint count, CJK = 2).
std::size_t visibleWidth(const std::string& text);

// width se lamba ho to kaat deta hai (ANSI escapes safe rehte hain,
// kaatne par "\x1b[0m" laga diya jata hai).
std::string truncateVisible(const std::string& text, std::size_t width, const std::string& ellipsis = "");

std::string padRight(const std::string& text, std::size_t width, char fill = ' ');
std::string padLeft(const std::string& text, std::size_t width, char fill = ' ');
std::string padCenter(const std::string& text, std::size_t width, char fill = ' ');

// ------------------------------------------------------------
//  Capability detection
// ------------------------------------------------------------

// stdout ek terminal hai (ya Windows console handle hai)? TERM=dumb -> false.
// Pipe/file par hamesha false — isliye tests me safe.
bool supportsAnsi();

// Upar wala + NO_COLOR / CLICOLOR_FORCE / TERM ka dhyan.
bool supportsColor();

// Force on/off (override), aur wapas auto-detect par.
void setColorEnabled(bool on);
void setColorAuto();
bool colorForced();                 // koi manual override laga hai?
bool colorEnabled();                // = supportsColor() (override ke saath)

// ------------------------------------------------------------
//  Table
// ------------------------------------------------------------

class Table {
public:
    enum class Border { None, Ascii, Single, Double, Rounded };
    enum class Align { Left, Right, Center };

private:
    std::vector<std::string> header_;
    std::vector<std::vector<std::string>> rows_;
    std::vector<Align> aligns_;
    Border border_ = Border::Ascii;
    std::size_t padding_ = 1;         // har cell ke dono taraf spaces
    std::size_t minWidth_ = 1;        // ek column ki minimum width
    std::size_t maxWidth_ = 0;        // 0 = jitna chahiye utna

public:
    Table() = default;

    Table& setBorder(Border border);
    Table& setPadding(std::size_t spaces);
    Table& setMinColumnWidth(std::size_t width);
    Table& setMaxWidth(std::size_t width);        // total table width (0 = auto)
    Table& setAlign(std::size_t column, Align align);
    Table& setHeader(const std::vector<std::string>& headers);
    Table& addRow(const std::vector<std::string>& cells);
    Table& clearRows();

    std::size_t columnCount() const;              // header + rows me sabse zyada
    std::size_t rowCount() const { return rows_.size(); }
    std::size_t headerCount() const { return header_.size(); }

    // Poora table ek string me (multi-line, '\n' se juda, last me '\n' nahi).
    std::string render() const;

    // Har column ki final width (render ke baad) — test/debug ke liye.
    std::vector<std::size_t> columnWidths() const;
};

// ------------------------------------------------------------
//  Box
// ------------------------------------------------------------

class Box {
public:
    enum class Border { Ascii, Single, Double, Rounded };

private:
    std::string title_;
    std::vector<std::string> lines_;
    Border border_ = Border::Single;
    std::size_t padding_ = 1;         // left/right andar ki khali jagah
    std::size_t width_ = 0;           // total width (0 = content ke hisaab se)

public:
    explicit Box(const std::string& title = "", Border border = Border::Single);

    Box& setTitle(const std::string& title);
    Box& setBorder(Border border);
    Box& setPadding(std::size_t spaces);
    Box& setWidth(std::size_t totalWidth);
    Box& addLine(const std::string& line);
    Box& setText(const std::string& text);        // "\n" par todta hai

    std::size_t lineCount() const { return lines_.size(); }
    std::size_t renderedWidth() const;            // total width jo render hoga
    std::string render() const;
};

// ------------------------------------------------------------
//  Spinner (string-only; khud kuch print nahi karta jab tak start/tick na ho)
// ------------------------------------------------------------

class Spinner {
public:
    enum class Frames { Ascii, Dots, Braille };

private:
    std::string label_;
    Frames frames_ = Frames::Ascii;
    std::size_t frame_ = 0;
    bool running_ = false;
    bool color_ = true;

public:
    explicit Spinner(std::string label = "", Frames frames = Frames::Ascii);

    Spinner& setLabel(const std::string& label);
    Spinner& setFrames(Frames frames);
    Spinner& setColor(bool on);

    std::size_t frameCount() const;
    std::size_t frameIndex() const { return frame_; }
    std::string frame() const;                    // aaj ka glyph
    std::string render() const;                   // "<frame> <label>"
    std::string renderLine() const;               // "\r" + render()
    bool running() const { return running_; }

    void advance();                               // agla frame (kuch print nahi)
    void start();                                 // pehla frame stdout par
    void tick();                                  // advance + stdout par
    void stop(const std::string& finalMessage = "");   // final line + '\n'
};

} // namespace Terminal
} // namespace nova
