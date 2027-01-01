# Terminal — ANSI colour, cursor, Table, Box, Spinner

Header: `#include <nova/Terminal.hpp>`

Sab kuch `nova::Terminal` namespace me hai. Har helper ek string deta hai
(khud print nahi karta), isliye test me check karna aasan hai.

```cpp
#include <nova/Terminal.hpp>

std::cout << nova::Terminal::paint("ok", nova::Terminal::Color::Green) << "\n";
std::cout << nova::Terminal::bold("Title") << "\n";
std::cout << nova::Terminal::fgRgb("truecolor", {255, 128, 0}) << "\n";
```

## Style / colour

| Function | Kya deta hai |
|---|---|
| `styleCode(Style)` | `"\x1b[1m"` ... `Style::Reset` -> `"\x1b[0m"` |
| `colorCode(Color)` / `bgColorCode(Color)` | 30-37 / 90-97, 40-47 / 100-107 |
| `reset()` | `"\x1b[0m"` |
| `styled(text, Style)` | bold/dim/italic/underline/reverse/... |
| `paint(text, fg, bg = Default)` | fg + optional bg, aakhir me reset |
| `fg256(text, n)` / `bg256(text, n)` | 256-colour palette (0..255, clamp) |
| `fgRgb(text, {r,g,b})` / `bgRgb(...)` | 24-bit truecolor |
| `bold/dim/underline/red/green/yellow/blue/magenta/cyan(text)` | chhote shortcuts |

`Style`: `Reset, Bold, Dim, Italic, Underline, Blink, Reverse, Hidden, Strikethrough`.
`Color`: `Default, Black, Red, Green, Yellow, Blue, Magenta, Cyan, White,
BrightBlack ... BrightWhite`.

## Cursor / screen

| Function | Sequence |
|---|---|
| `cursorUp(n)` / `cursorDown(n)` / `cursorForward(n)` / `cursorBack(n)` | `\x1b[nA` ... |
| `cursorNextLine(n)` / `cursorPrevLine(n)` | `\x1b[nE` / `\x1b[nF` |
| `cursorTo(col, row)` | 1-based, `\x1b[row;colH` |
| `cursorToColumn(col)` | `\x1b[colG` |
| `cursorHome()` / `cursorHide()` / `cursorShow()` | `\x1b[H`, `\x1b[?25l`, `\x1b[?25h` |
| `saveCursor()` / `restoreCursor()` | `\x1b[s` / `\x1b[u` |
| `clearScreen()` / `clearLine()` | `\x1b[2J`, `\x1b[2K` |
| `clearToEndOfLine()` / `clearToStartOfLine()` | `\x1b[K`, `\x1b[1K` |
| `clearToEndOfScreen()` / `clearToStartOfScreen()` | `\x1b[J`, `\x1b[1J` |
| `scrollUp(n)` / `scrollDown(n)` / `beep()` | `\x1b[nS`, `\x1b[nT`, `\x07` |

## ANSI-aware width (colour se alignment nahi tootta)

| Function | Kya karta hai |
|---|---|
| `stripAnsi(text)` | saare escape sequences hata deta hai |
| `visibleWidth(text)` | screen par kitne columns (ANSI ignore, UTF-8 codepoint, CJK = 2) |
| `truncateVisible(text, width, ellipsis = "")` | width se lamba ho to kaat deta hai, ANSI safe |
| `padRight/padLeft/padCenter(text, width, fill = ' ')` | visible width ke hisaab se padding |

```cpp
const std::string cell = nova::Terminal::paint("pass", nova::Terminal::Color::Green);
nova::Terminal::visibleWidth(cell);        // 4 (colour bytes nahi ginte)
```

## Detection

| Function | Kya karta hai |
|---|---|
| `supportsAnsi()` | stdout terminal hai? (`isatty` / `GetConsoleMode`), `TERM=dumb` -> false. Windows par VT mode on kar deta hai |
| `supportsColor()` | upar wala + `NO_COLOR` (off), `CLICOLOR_FORCE` (on), `TERM`, `COLORTERM` |
| `setColorEnabled(bool)` | force on/off (test me kaam aata hai) |
| `setColorAuto()` | wapas auto-detect |
| `colorForced()` / `colorEnabled()` | override laga hai? / abhi colour on hai? |

Pipe ya file par (jaise ctest) `supportsColor()` **false** hota hai — isliye
libraries safe rehti hain.

## Table

```cpp
nova::Terminal::Table t;
t.setBorder(nova::Terminal::Table::Border::Rounded)   // None, Ascii, Single, Double, Rounded
 .setHeader({"name", "status"})
 .setAlign(1, nova::Terminal::Table::Align::Left)      // Left, Right, Center
 .addRow({"build", nova::Terminal::paint("pass", nova::Terminal::Color::Green)})
 .addRow({"lint", "ok"});
std::cout << t.render() << "\n";
```

| Method | Kya karta hai |
|---|---|
| `setBorder(Border)` | `None` = sirf spaces, baaki = box drawing chars |
| `setHeader(vector<string>)` | header row (+ separator) |
| `addRow(vector<string>)` / `clearRows()` | data rows |
| `setAlign(col, Align)` | per-column alignment |
| `setPadding(n)` | har cell ke dono taraf spaces (default 1) |
| `setMinColumnWidth(n)` | column ki minimum width |
| `setMaxWidth(total)` | total table width — sabse chaudi columns sikudte hain |
| `render()` | poora table ek string me (`'\n'` se juda, last me `'\n'` nahi) |
| `columnWidths()` / `columnCount()` / `rowCount()` / `headerCount()` | naapa-tola |

Column width `visibleWidth()` se nikalta hai, isliye **coloured cell** bhi
theek align rehta hai. Box drawing chars UTF-8 me escape sequences se bante
hain (source file pure ASCII rehti hai — MSVC par bhi safe).

## Box

```cpp
nova::Terminal::Box box("Deploy");
box.setBorder(nova::Terminal::Box::Border::Rounded);   // Ascii, Single, Double, Rounded
box.setText("version 1.2.3\nregion: ap-south-1");      // '\n' par tootta hai
std::cout << box.render() << "\n";
```

| Method | Kya karta hai |
|---|---|
| `Box(title, border)` | title top border me aata hai |
| `setTitle` / `setBorder` / `setPadding` / `setWidth(total)` | look |
| `addLine(line)` / `setText(text)` | content |
| `render()` / `lineCount()` / `renderedWidth()` | output |

## Spinner

```cpp
nova::Terminal::Spinner spinner("connecting", nova::Terminal::Spinner::Frames::Braille);
spinner.start();
spinner.tick();          // advance + stdout par "\r..."
spinner.stop("connected");
```

| Method | Kya karta hai |
|---|---|
| `frame()` / `render()` / `renderLine()` | pure string (koi I/O nahi) |
| `advance()` | agla frame, print nahi |
| `start()` / `tick()` / `stop(msg)` | stdout par live spinner |
| `setFrames(Frames)` | `Ascii` (4), `Dots` (3), `Braille` (10) |
| `setLabel` / `setColor` / `frameCount` / `frameIndex` / `running` | |

> Note: `nova::Log.hpp` me bhi ek `nova::Spinner` hai (Log ke saath). Ye
> `nova::Terminal::Spinner` hai — dono alag hain, dono ek saath include ho
> sakte hain (naam qualified likho).
