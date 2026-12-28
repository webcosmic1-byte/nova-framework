#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <nova/Game/Sprite.hpp>      // Canvas, Rgba, Image

namespace nova {

// ============================================================
//  nova::Game font — bitmap text + TTF metrics
//
//  Do cheezein hain:
//
//  1) nova::BitmapFont — built-in 8x8 ASCII font. Har glyph 8 row ka
//     bitmap hai (har row ek byte, MSB = sabse left pixel). Isse
//     seedha Canvas par text likh sakte ho, bina kisi font file ke.
//
//         const nova::BitmapFont& font = nova::BitmapFont::standard();
//         nova::Canvas canvas(160, 40);
//         font.drawText(canvas, "Hello", 4, 4, nova::kWhite);
//         font.measureText("Hello").width;          // 40 (5 * 8)
//         font.drawText(canvas, "Right", 156, 20, nova::kWhite,
//                       nova::BitmapFont::Align::Right);
//         font.drawTextWrapped(canvas, "lamba text jo wrap hoga", 4, 4, 80,
//                              nova::kWhite);
//
//  2) nova::TtfFont — .ttf file ke METRICS (koi rasterising nahi).
//     `head` (unitsPerEm), `hhea` (ascender/descender/lineGap),
//     `hmtx` (advance width), `cmap` (format 4, char -> glyph id) aur
//     `maxp` (numGlyphs) padhta hai. Isse pata chalta hai ki ek string
//     kitni chaudi hogi aur line kitni unchi.
//
//         nova::TtfFont ttf;
//         if (!ttf.loadFile("font.ttf")) {
//             std::string err = ttf.lastError();
//         }
//         ttf.glyphIndex(U'A');                     // glyph id (0 = nahi hai)
//         ttf.advance(U'A');                        // font units me
//         ttf.advanceFor(U'A', 16.0f);              // 16px par pixels me
//         ttf.measureText("Hello", 16.0f);          // width in pixels
//         ttf.lineHeight(16.0f);                    // ascender - descender + lineGap
//
//  Koi external library nahi, koi platform code nahi.
// ============================================================

// ============================================================
//  nova::BitmapFont — 8x8 ASCII bitmap font
//
//  Glyph ka data: 8 byte, har byte ek row (upar se neeche), har byte ka
//  MSB (0x80) sabse left pixel. 128 glyph hote hain (ASCII 0..127).
//
//  Text layout:
//    - ek glyph ki chaudai = `advance()` pixel (default 8)
//    - ek line ki unchai = `lineSpacing()` pixel (default 8)
//    - '\n' se nayi line shuru hoti hai
//    - '\t' ek space ki tarah draw hota hai (uski chaudai bhi 1 advance)
//    - 0..127 ke bahar ka char -> '?' glyph
// ============================================================
class BitmapFont {
public:
    static constexpr int kGlyphWidth = 8;
    static constexpr int kGlyphHeight = 8;
    static constexpr int kGlyphCount = 128;

    // ek glyph ke 8 rows
    using Glyph = std::array<std::uint8_t, kGlyphHeight>;

    // text kis taraf se shuru hoga
    enum class Align {
        Left,       // x = left edge
        Center,     // x = beech
        Right       // x = right edge
    };

    struct TextSize {
        int width = 0;      // sabse lambi line ki chaudai (pixels)
        int height = 0;     // lines * lineSpacing (pixels)
    };

    BitmapFont();                                   // built-in 8x8 font
    static const BitmapFont& standard();            // shared built-in instance

    Glyph glyph(char c) const;                      // 0..127 ke bahar -> '?'
    bool hasGlyph(char c) const;                    // 0..127 -> true (khaali bhi ho sakta)
    void setGlyph(char c, const Glyph& rows);       // apna glyph daal do
    void resetGlyphs();                             // built-in font wapas

    int advance() const { return advance_; }
    void setAdvance(int pixels);                    // 1..64 (bahar -> clamp)
    int lineSpacing() const { return lineSpacing_; }
    void setLineSpacing(int pixels);                // 1..64 (bahar -> clamp)

    // ---- naapna ----
    TextSize measureText(const std::string& text) const;
    int measureWidth(const std::string& text) const;      // sabse lambi line
    int measureHeight(const std::string& text) const;     // lines * lineSpacing
    static int lineCount(const std::string& text);        // '\n' se ginti (khaali -> 1)

    // ---- likhna ----
    // return = kitni lines likhi gayi
    int drawText(Canvas& canvas, const std::string& text, int x, int y, Rgba color,
                 Align align = Align::Left) const;

    // word wrap: maxWidth (pixels) me jitna aaye; shabd beech me na toota,
    // ek hi shabd maxWidth se lamba ho to letter-by-letter toota jaata hai
    int drawTextWrapped(Canvas& canvas, const std::string& text, int x, int y, int maxWidth,
                        Rgba color, Align align = Align::Left) const;

    // ek glyph draw karo (canvas ke bahar clip)
    void drawGlyph(Canvas& canvas, char c, int x, int y, Rgba color) const;

private:
    std::array<Glyph, kGlyphCount> glyphs_;
    int advance_ = kGlyphWidth;
    int lineSpacing_ = kGlyphHeight;
};

// ============================================================
//  nova::TtfFont — .ttf ke metrics (sirf metrics, koi rasterising nahi)
//
//  Kaunse tables padhe jaate hain:
//    head   -> unitsPerEm, magic number (0x5F0F3CF5) check
//    hhea   -> ascender, descender, lineGap, numberOfHMetrics
//    hmtx   -> har glyph ki advance width
//    cmap   -> format 4 subtable (BMP): char -> glyph id
//    maxp   -> numGlyphs
//
//  Units: advance / ascender / descender sab "font units" me hain
//  (unitsPerEm ke hisaab se). Pixel me badalne ke liye *For(sizePx)
//  wale functions use karo — wo `sizePx / unitsPerEm` se scale karte hain.
//
//  Kuch bhi galat ho (chhota file, table file ke bahar, format 4 cmap
//  nahi mila) to load() false deta hai aur lastError() me wajah hoti hai.
// ============================================================
class TtfFont {
public:
    TtfFont() = default;

    // bytes: poori .ttf file ka content
    bool load(const std::vector<std::uint8_t>& bytes);
    bool loadFile(const std::string& path);

    bool loaded() const { return loaded_; }
    void clear();
    const std::string& lastError() const { return lastError_; }

    // ---- raw metrics (font units) ----
    int unitsPerEm() const { return unitsPerEm_; }
    int numGlyphs() const { return numGlyphs_; }
    int ascenderUnits() const { return ascender_; }
    int descenderUnits() const { return descender_; }       // aksar negative hota hai
    int lineGapUnits() const { return lineGap_; }
    int numberOfHMetrics() const { return numberOfHMetrics_; }

    // ---- char -> glyph ----
    std::uint32_t glyphIndex(char32_t codepoint) const;    // nahi mila -> 0 (.notdef)
    bool hasGlyph(char32_t codepoint) const { return glyphIndex(codepoint) != 0; }

    // ---- advance widths ----
    int advanceUnits(std::uint32_t glyphId) const;         // galat glyph id -> 0
    int advance(char32_t codepoint) const;                 // char ka advance, font units

    // ---- pixel size ke hisaab se ----
    float scaleFor(float sizePx) const;                    // sizePx / unitsPerEm
    float advanceFor(char32_t codepoint, float sizePx) const;
    float ascender(float sizePx) const;                    // positive
    float descender(float sizePx) const;                   // aksar negative
    float lineHeight(float sizePx) const;                  // (ascender - descender + lineGap)

    // UTF-8 string ki total chaudai (pixels). '\n' width me nahi judta.
    float measureText(const std::string& utf8, float sizePx) const;

private:
    std::uint16_t read16(std::size_t offset) const;
    std::int16_t readSigned16(std::size_t offset) const;
    std::uint32_t read32(std::size_t offset) const;

    std::vector<std::uint8_t> data_;
    std::size_t cmapOffset_ = 0;          // format 4 subtable ki shuruaat
    std::size_t cmapLength_ = 0;          // us subtable ki length
    std::size_t hmtxOffset_ = 0;
    std::size_t hmtxLength_ = 0;
    int unitsPerEm_ = 0;
    int numGlyphs_ = 0;
    int ascender_ = 0;
    int descender_ = 0;
    int lineGap_ = 0;
    int numberOfHMetrics_ = 0;
    bool loaded_ = false;
    std::string lastError_;
};

// UTF-8 string ko codepoints me todo (galat byte -> U+FFFD)
std::vector<char32_t> utf8Decode(const std::string& text);

} // namespace nova
