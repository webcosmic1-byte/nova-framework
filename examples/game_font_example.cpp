// ============================================================
//  nova::Game font — chhota example (bitmap text + TTF metrics)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_font_example            (bitmap text)
//         ./build/example_game_font_example a.ttf      (TTF metrics bhi)
// ============================================================

#include <nova/Game.hpp>

#include <iostream>
#include <string>

namespace {

// canvas ko console par dikhane ke liye — pixel wala akshar '#', khaali '.'
void printCanvas(const nova::Canvas& canvas, const std::string& title)
{
    std::cout << title << " (" << canvas.width() << "x" << canvas.height() << ")\n";
    for (int y = 0; y < canvas.height(); ++y) {
        std::string line;
        for (int x = 0; x < canvas.width(); ++x) {
            line += (canvas.pixel(x, y).a > 32) ? '#' : '.';
        }
        std::cout << "  " << line << "\n";
    }
}

} // namespace

int main(int argc, char** argv)
{
    const nova::BitmapFont& font = nova::BitmapFont::standard();

    // ---- 1. naapna ----
    const nova::BitmapFont::TextSize size = font.measureText("Hello, nova!");
    std::cout << "measureText    : \"Hello, nova!\" = " << size.width << "x" << size.height
              << " px (advance " << font.advance() << ", lineSpacing " << font.lineSpacing()
              << ")\n";

    const nova::BitmapFont::TextSize twoLines = font.measureText("pehli line\ndoosri");
    std::cout << "do line        : " << twoLines.width << "x" << twoLines.height << " px\n";

    // ---- 2. seedha canvas par likho ----
    nova::Canvas canvas(120, 40);
    font.drawText(canvas, "Hello", 4, 4, nova::kWhite);
    font.drawText(canvas, "nova!", 4, 12, nova::Rgba(0, 255, 128, 255));
    printCanvas(canvas, "canvas");

    // ---- 3. alignment: left / center / right ----
    nova::Canvas aligned(120, 32);
    aligned.fillRect(0, 0, 120, 1, nova::Rgba(80, 80, 80, 255));
    font.drawText(aligned, "Left", 2, 2, nova::kWhite, nova::BitmapFont::Align::Left);
    font.drawText(aligned, "Center", 60, 12, nova::kWhite, nova::BitmapFont::Align::Center);
    font.drawText(aligned, "Right", 118, 22, nova::kWhite, nova::BitmapFont::Align::Right);
    printCanvas(aligned, "aligned");

    // ---- 4. word wrap: 80 px me text todo ----
    nova::Canvas wrapped(80, 48);
    const int lines = font.drawTextWrapped(wrapped,
                                           "ek lamba vaakya jo 80 pixel me wrap ho jayega",
                                           0, 0, 80, nova::kWhite);
    std::cout << "wrapped        : " << lines << " lines\n";
    printCanvas(wrapped, "wrapped");

    // ---- 5. apna glyph: 'X' ko poora bhara block bana do ----
    nova::BitmapFont custom;
    nova::BitmapFont::Glyph block;
    block.fill(0xFF);
    custom.setGlyph('X', block);
    custom.setAdvance(10);
    nova::Canvas bar(60, 10);
    custom.drawText(bar, "XXXX", 0, 0, nova::Rgba(255, 200, 0, 255));
    std::cout << "custom glyph   : 'XXXX' ki chaudai = " << custom.measureText("XXXX").width
              << " px (advance 10)\n";
    printCanvas(bar, "bar");

    // ---- 6. TTF metrics (agar command line par font file di ho) ----
    if (argc < 2) {
        std::cout << "TTF metrics    : font file ka path do — "
                     "./example_game_font_example path/to/font.ttf\n";
        return 0;
    }

    nova::TtfFont ttf;
    if (!ttf.loadFile(argv[1])) {
        std::cout << "TTF load fail  : " << ttf.lastError() << "\n";
        return 1;
    }

    std::cout << "TTF            : " << argv[1] << "\n";
    std::cout << "  unitsPerEm   : " << ttf.unitsPerEm() << "\n";
    std::cout << "  numGlyphs    : " << ttf.numGlyphs() << "\n";
    std::cout << "  ascender     : " << ttf.ascenderUnits() << " units\n";
    std::cout << "  descender    : " << ttf.descenderUnits() << " units\n";
    std::cout << "  lineGap      : " << ttf.lineGapUnits() << " units\n";
    std::cout << "  'A' glyph id : " << ttf.glyphIndex(U'A')
              << " (hai? " << (ttf.hasGlyph(U'A') ? "haan" : "nahi") << ")\n";

    const float sizePx = 16.0f;
    std::cout << "  16px par     : advance('A') = " << ttf.advanceFor(U'A', sizePx)
              << ", ascender = " << ttf.ascender(sizePx)
              << ", descender = " << ttf.descender(sizePx)
              << ", lineHeight = " << ttf.lineHeight(sizePx) << "\n";
    std::cout << "  measureText  : \"Hello, nova!\" @16px = "
              << ttf.measureText("Hello, nova!", sizePx) << " px\n";

    return 0;
}
