// ============================================================
//  nova::Game font — implementation
// ============================================================

#include <nova/Game/Font.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>

namespace nova {

namespace {

// ============================================================
//  Built-in 8x8 ASCII font
//
//  Public domain 8x8 monochrome bitmap font (font8x8_basic).
//  Author: Daniel Hepper <daniel@hepper.net>, based on the public
//  domain IBM VGA 8x8 font by Marcel Sondaar.
//  Har glyph = 8 byte, ek byte ek row (upar se neeche), MSB = left.
// ============================================================
const std::array<std::array<std::uint8_t, 8>, 128> kBuiltinGlyphs = {{
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x00
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x01
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x02
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x03
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x04
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x05
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x06
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x07
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x08
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x09
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x0A
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x0B
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x0C
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x0D
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x0E
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x0F
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x10
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x11
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x12
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x13
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x14
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x15
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x16
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x17
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x18
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x19
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x1A
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x1B
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x1C
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x1D
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x1E
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x1F
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x20
    { 0x18, 0x3C, 0x3C, 0x18, 0x18, 0x00, 0x18, 0x00 },   // 0x21
    { 0x36, 0x36, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x22
    { 0x36, 0x36, 0x7F, 0x36, 0x7F, 0x36, 0x36, 0x00 },   // 0x23
    { 0x0C, 0x3E, 0x03, 0x1E, 0x30, 0x1F, 0x0C, 0x00 },   // 0x24
    { 0x00, 0x63, 0x33, 0x18, 0x0C, 0x66, 0x63, 0x00 },   // 0x25
    { 0x1C, 0x36, 0x1C, 0x6E, 0x3B, 0x33, 0x6E, 0x00 },   // 0x26
    { 0x06, 0x06, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x27
    { 0x18, 0x0C, 0x06, 0x06, 0x06, 0x0C, 0x18, 0x00 },   // 0x28
    { 0x06, 0x0C, 0x18, 0x18, 0x18, 0x0C, 0x06, 0x00 },   // 0x29
    { 0x00, 0x66, 0x3C, 0xFF, 0x3C, 0x66, 0x00, 0x00 },   // 0x2A
    { 0x00, 0x0C, 0x0C, 0x3F, 0x0C, 0x0C, 0x00, 0x00 },   // 0x2B
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C, 0x06 },   // 0x2C
    { 0x00, 0x00, 0x00, 0x3F, 0x00, 0x00, 0x00, 0x00 },   // 0x2D
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C, 0x00 },   // 0x2E
    { 0x60, 0x30, 0x18, 0x0C, 0x06, 0x03, 0x01, 0x00 },   // 0x2F
    { 0x3E, 0x63, 0x73, 0x7B, 0x6F, 0x67, 0x3E, 0x00 },   // 0x30
    { 0x0C, 0x0E, 0x0C, 0x0C, 0x0C, 0x0C, 0x3F, 0x00 },   // 0x31
    { 0x1E, 0x33, 0x30, 0x1C, 0x06, 0x33, 0x3F, 0x00 },   // 0x32
    { 0x1E, 0x33, 0x30, 0x1C, 0x30, 0x33, 0x1E, 0x00 },   // 0x33
    { 0x38, 0x3C, 0x36, 0x33, 0x7F, 0x30, 0x78, 0x00 },   // 0x34
    { 0x3F, 0x03, 0x1F, 0x30, 0x30, 0x33, 0x1E, 0x00 },   // 0x35
    { 0x1C, 0x06, 0x03, 0x1F, 0x33, 0x33, 0x1E, 0x00 },   // 0x36
    { 0x3F, 0x33, 0x30, 0x18, 0x0C, 0x0C, 0x0C, 0x00 },   // 0x37
    { 0x1E, 0x33, 0x33, 0x1E, 0x33, 0x33, 0x1E, 0x00 },   // 0x38
    { 0x1E, 0x33, 0x33, 0x3E, 0x30, 0x18, 0x0E, 0x00 },   // 0x39
    { 0x00, 0x0C, 0x0C, 0x00, 0x00, 0x0C, 0x0C, 0x00 },   // 0x3A
    { 0x00, 0x0C, 0x0C, 0x00, 0x00, 0x0C, 0x0C, 0x06 },   // 0x3B
    { 0x18, 0x0C, 0x06, 0x03, 0x06, 0x0C, 0x18, 0x00 },   // 0x3C
    { 0x00, 0x00, 0x3F, 0x00, 0x00, 0x3F, 0x00, 0x00 },   // 0x3D
    { 0x06, 0x0C, 0x18, 0x30, 0x18, 0x0C, 0x06, 0x00 },   // 0x3E
    { 0x1E, 0x33, 0x30, 0x18, 0x0C, 0x00, 0x0C, 0x00 },   // 0x3F
    { 0x3E, 0x63, 0x7B, 0x7B, 0x7B, 0x03, 0x1E, 0x00 },   // 0x40
    { 0x0C, 0x1E, 0x33, 0x33, 0x3F, 0x33, 0x33, 0x00 },   // 0x41
    { 0x3F, 0x66, 0x66, 0x3E, 0x66, 0x66, 0x3F, 0x00 },   // 0x42
    { 0x3C, 0x66, 0x03, 0x03, 0x03, 0x66, 0x3C, 0x00 },   // 0x43
    { 0x1F, 0x36, 0x66, 0x66, 0x66, 0x36, 0x1F, 0x00 },   // 0x44
    { 0x7F, 0x46, 0x16, 0x1E, 0x16, 0x46, 0x7F, 0x00 },   // 0x45
    { 0x7F, 0x46, 0x16, 0x1E, 0x16, 0x06, 0x0F, 0x00 },   // 0x46
    { 0x3C, 0x66, 0x03, 0x03, 0x73, 0x66, 0x7C, 0x00 },   // 0x47
    { 0x33, 0x33, 0x33, 0x3F, 0x33, 0x33, 0x33, 0x00 },   // 0x48
    { 0x1E, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00 },   // 0x49
    { 0x78, 0x30, 0x30, 0x30, 0x33, 0x33, 0x1E, 0x00 },   // 0x4A
    { 0x67, 0x66, 0x36, 0x1E, 0x36, 0x66, 0x67, 0x00 },   // 0x4B
    { 0x0F, 0x06, 0x06, 0x06, 0x46, 0x66, 0x7F, 0x00 },   // 0x4C
    { 0x63, 0x77, 0x7F, 0x7F, 0x6B, 0x63, 0x63, 0x00 },   // 0x4D
    { 0x63, 0x67, 0x6F, 0x7B, 0x73, 0x63, 0x63, 0x00 },   // 0x4E
    { 0x1C, 0x36, 0x63, 0x63, 0x63, 0x36, 0x1C, 0x00 },   // 0x4F
    { 0x3F, 0x66, 0x66, 0x3E, 0x06, 0x06, 0x0F, 0x00 },   // 0x50
    { 0x1E, 0x33, 0x33, 0x33, 0x3B, 0x1E, 0x38, 0x00 },   // 0x51
    { 0x3F, 0x66, 0x66, 0x3E, 0x36, 0x66, 0x67, 0x00 },   // 0x52
    { 0x1E, 0x33, 0x07, 0x0E, 0x38, 0x33, 0x1E, 0x00 },   // 0x53
    { 0x3F, 0x2D, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00 },   // 0x54
    { 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x3F, 0x00 },   // 0x55
    { 0x33, 0x33, 0x33, 0x33, 0x33, 0x1E, 0x0C, 0x00 },   // 0x56
    { 0x63, 0x63, 0x63, 0x6B, 0x7F, 0x77, 0x63, 0x00 },   // 0x57
    { 0x63, 0x63, 0x36, 0x1C, 0x1C, 0x36, 0x63, 0x00 },   // 0x58
    { 0x33, 0x33, 0x33, 0x1E, 0x0C, 0x0C, 0x1E, 0x00 },   // 0x59
    { 0x7F, 0x63, 0x31, 0x18, 0x4C, 0x66, 0x7F, 0x00 },   // 0x5A
    { 0x1E, 0x06, 0x06, 0x06, 0x06, 0x06, 0x1E, 0x00 },   // 0x5B
    { 0x03, 0x06, 0x0C, 0x18, 0x30, 0x60, 0x40, 0x00 },   // 0x5C
    { 0x1E, 0x18, 0x18, 0x18, 0x18, 0x18, 0x1E, 0x00 },   // 0x5D
    { 0x08, 0x1C, 0x36, 0x63, 0x00, 0x00, 0x00, 0x00 },   // 0x5E
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF },   // 0x5F
    { 0x0C, 0x0C, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x60
    { 0x00, 0x00, 0x1E, 0x30, 0x3E, 0x33, 0x6E, 0x00 },   // 0x61
    { 0x07, 0x06, 0x06, 0x3E, 0x66, 0x66, 0x3B, 0x00 },   // 0x62
    { 0x00, 0x00, 0x1E, 0x33, 0x03, 0x33, 0x1E, 0x00 },   // 0x63
    { 0x38, 0x30, 0x30, 0x3e, 0x33, 0x33, 0x6E, 0x00 },   // 0x64
    { 0x00, 0x00, 0x1E, 0x33, 0x3f, 0x03, 0x1E, 0x00 },   // 0x65
    { 0x1C, 0x36, 0x06, 0x0f, 0x06, 0x06, 0x0F, 0x00 },   // 0x66
    { 0x00, 0x00, 0x6E, 0x33, 0x33, 0x3E, 0x30, 0x1F },   // 0x67
    { 0x07, 0x06, 0x36, 0x6E, 0x66, 0x66, 0x67, 0x00 },   // 0x68
    { 0x0C, 0x00, 0x0E, 0x0C, 0x0C, 0x0C, 0x1E, 0x00 },   // 0x69
    { 0x30, 0x00, 0x30, 0x30, 0x30, 0x33, 0x33, 0x1E },   // 0x6A
    { 0x07, 0x06, 0x66, 0x36, 0x1E, 0x36, 0x67, 0x00 },   // 0x6B
    { 0x0E, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x1E, 0x00 },   // 0x6C
    { 0x00, 0x00, 0x33, 0x7F, 0x7F, 0x6B, 0x63, 0x00 },   // 0x6D
    { 0x00, 0x00, 0x1F, 0x33, 0x33, 0x33, 0x33, 0x00 },   // 0x6E
    { 0x00, 0x00, 0x1E, 0x33, 0x33, 0x33, 0x1E, 0x00 },   // 0x6F
    { 0x00, 0x00, 0x3B, 0x66, 0x66, 0x3E, 0x06, 0x0F },   // 0x70
    { 0x00, 0x00, 0x6E, 0x33, 0x33, 0x3E, 0x30, 0x78 },   // 0x71
    { 0x00, 0x00, 0x3B, 0x6E, 0x66, 0x06, 0x0F, 0x00 },   // 0x72
    { 0x00, 0x00, 0x3E, 0x03, 0x1E, 0x30, 0x1F, 0x00 },   // 0x73
    { 0x08, 0x0C, 0x3E, 0x0C, 0x0C, 0x2C, 0x18, 0x00 },   // 0x74
    { 0x00, 0x00, 0x33, 0x33, 0x33, 0x33, 0x6E, 0x00 },   // 0x75
    { 0x00, 0x00, 0x33, 0x33, 0x33, 0x1E, 0x0C, 0x00 },   // 0x76
    { 0x00, 0x00, 0x63, 0x6B, 0x7F, 0x7F, 0x36, 0x00 },   // 0x77
    { 0x00, 0x00, 0x63, 0x36, 0x1C, 0x36, 0x63, 0x00 },   // 0x78
    { 0x00, 0x00, 0x33, 0x33, 0x33, 0x3E, 0x30, 0x1F },   // 0x79
    { 0x00, 0x00, 0x3F, 0x19, 0x0C, 0x26, 0x3F, 0x00 },   // 0x7A
    { 0x38, 0x0C, 0x0C, 0x07, 0x0C, 0x0C, 0x38, 0x00 },   // 0x7B
    { 0x18, 0x18, 0x18, 0x00, 0x18, 0x18, 0x18, 0x00 },   // 0x7C
    { 0x07, 0x0C, 0x0C, 0x38, 0x0C, 0x0C, 0x07, 0x00 },   // 0x7D
    { 0x6E, 0x3B, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x7E
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   // 0x7F
}};

int clampSpacing(int value)
{
    // header ka wada: 1..64, bahar ka value clamp hota hai (ignore nahi)
    if (value < 1) { return 1; }
    if (value > 64) { return 64; }
    return value;
}

} // namespace

// ============================================================
//  BitmapFont
// ============================================================
BitmapFont::BitmapFont()
{
    resetGlyphs();
}

const BitmapFont& BitmapFont::standard()
{
    static const BitmapFont font;
    return font;
}

void BitmapFont::resetGlyphs()
{
    glyphs_ = kBuiltinGlyphs;
    advance_ = kGlyphWidth;
    lineSpacing_ = kGlyphHeight;
}

BitmapFont::Glyph BitmapFont::glyph(char c) const
{
    const unsigned char code = static_cast<unsigned char>(c);
    if (code >= static_cast<unsigned char>(kGlyphCount)) {
        return glyphs_[static_cast<std::size_t>('?')];
    }
    return glyphs_[static_cast<std::size_t>(code)];
}

bool BitmapFont::hasGlyph(char c) const
{
    const unsigned char code = static_cast<unsigned char>(c);
    return code < static_cast<unsigned char>(kGlyphCount);
}

void BitmapFont::setGlyph(char c, const Glyph& rows)
{
    const unsigned char code = static_cast<unsigned char>(c);
    if (code >= static_cast<unsigned char>(kGlyphCount)) { return; }
    glyphs_[static_cast<std::size_t>(code)] = rows;
}

void BitmapFont::setAdvance(int pixels)
{
    advance_ = clampSpacing(pixels);
}

void BitmapFont::setLineSpacing(int pixels)
{
    lineSpacing_ = clampSpacing(pixels);
}

int BitmapFont::lineCount(const std::string& text)
{
    int lines = 1;
    for (const char c : text) {
        if (c == '\n') { ++lines; }
    }
    return lines;
}

BitmapFont::TextSize BitmapFont::measureText(const std::string& text) const
{
    TextSize size;
    int longest = 0;
    int current = 0;
    for (const char c : text) {
        if (c == '\n') {
            longest = std::max(longest, current);
            current = 0;
        } else {
            ++current;
        }
    }
    longest = std::max(longest, current);
    size.width = longest * advance_;
    size.height = lineCount(text) * lineSpacing_;
    return size;
}

int BitmapFont::measureWidth(const std::string& text) const
{
    return measureText(text).width;
}

int BitmapFont::measureHeight(const std::string& text) const
{
    return measureText(text).height;
}

void BitmapFont::drawGlyph(Canvas& canvas, char c, int x, int y, Rgba color) const
{
    if (canvas.empty() || color.a == 0) { return; }
    const char shown = (c == '\t') ? ' ' : c;
    const Glyph rows = glyph(shown);
    for (int row = 0; row < kGlyphHeight; ++row) {
        const std::uint8_t bits = rows[static_cast<std::size_t>(row)];
        if (bits == 0) { continue; }
        for (int column = 0; column < kGlyphWidth; ++column) {
            if ((bits & (1u << (kGlyphWidth - 1 - column))) == 0) { continue; }
            const int px = x + column;
            const int py = y + row;
            if (px < 0 || py < 0 || px >= canvas.width() || py >= canvas.height()) { continue; }
            canvas.setPixel(px, py, blendOver(canvas.pixel(px, py), color));
        }
    }
}

int BitmapFont::drawText(Canvas& canvas, const std::string& text, int x, int y, Rgba color,
                         Align align) const
{
    int lineIndex = 0;
    std::size_t start = 0;
    while (true) {
        const std::size_t newline = text.find('\n', start);
        const std::string line = (newline == std::string::npos)
                                     ? text.substr(start)
                                     : text.substr(start, newline - start);

        const int lineWidth = static_cast<int>(line.size()) * advance_;
        int lineX = x;
        if (align == Align::Center) {
            lineX = x - lineWidth / 2;
        } else if (align == Align::Right) {
            lineX = x - lineWidth;
        }
        const int lineY = y + lineIndex * lineSpacing_;
        for (std::size_t i = 0; i < line.size(); ++i) {
            drawGlyph(canvas, line[i], lineX + static_cast<int>(i) * advance_, lineY, color);
        }

        ++lineIndex;
        if (newline == std::string::npos) { break; }
        start = newline + 1;
    }
    return lineIndex;
}

int BitmapFont::drawTextWrapped(Canvas& canvas, const std::string& text, int x, int y,
                                int maxWidth, Rgba color, Align align) const
{
    // wrap karne ki koi jagah nahi -> seedha normal draw
    if (maxWidth <= 0) { return drawText(canvas, text, x, y, color, align); }

    const int maxChars = std::max(1, maxWidth / advance_);

    // pehle paragraphs ( '\n' se alag ), phir har paragraph ke shabd
    std::vector<std::string> lines;
    std::size_t paragraphStart = 0;
    while (true) {
        const std::size_t newline = text.find('\n', paragraphStart);
        const std::string paragraph = (newline == std::string::npos)
                                          ? text.substr(paragraphStart)
                                          : text.substr(paragraphStart, newline - paragraphStart);

        std::string current;
        std::size_t pos = 0;
        while (pos <= paragraph.size()) {
            // agla shabd
            const std::size_t space = paragraph.find(' ', pos);
            const std::string word = (space == std::string::npos)
                                         ? paragraph.substr(pos)
                                         : paragraph.substr(pos, space - pos);

            std::string candidate = current.empty() ? word : (current + " " + word);
            if (static_cast<int>(candidate.size()) <= maxChars) {
                current = candidate;
            } else if (!current.empty()) {
                lines.push_back(current);
                current.clear();
                candidate = word;
                if (static_cast<int>(candidate.size()) <= maxChars) {
                    current = candidate;
                } else {
                    current = word;
                }
            } else {
                current = word;
            }

            // ek hi shabd maxChars se lamba -> letter-by-letter todo
            while (static_cast<int>(current.size()) > maxChars) {
                lines.push_back(current.substr(0, static_cast<std::size_t>(maxChars)));
                current = current.substr(static_cast<std::size_t>(maxChars));
            }

            if (space == std::string::npos) { break; }
            pos = space + 1;
        }
        lines.push_back(current);

        if (newline == std::string::npos) { break; }
        paragraphStart = newline + 1;
    }

    int lineIndex = 0;
    for (const std::string& line : lines) {
        const int lineWidth = static_cast<int>(line.size()) * advance_;
        int lineX = x;
        if (align == Align::Center) {
            lineX = x - lineWidth / 2;
        } else if (align == Align::Right) {
            lineX = x - lineWidth;
        }
        const int lineY = y + lineIndex * lineSpacing_;
        for (std::size_t i = 0; i < line.size(); ++i) {
            drawGlyph(canvas, line[i], lineX + static_cast<int>(i) * advance_, lineY, color);
        }
        ++lineIndex;
    }
    return lineIndex;
}

// ============================================================
//  utf8Decode
// ============================================================
std::vector<char32_t> utf8Decode(const std::string& text)
{
    std::vector<char32_t> out;
    std::size_t i = 0;
    while (i < text.size()) {
        const unsigned char lead = static_cast<unsigned char>(text[i]);
        int extra = 0;
        char32_t value = 0;
        if (lead < 0x80) {
            value = lead;
            extra = 0;
        } else if ((lead & 0xE0) == 0xC0) {
            value = static_cast<char32_t>(lead & 0x1F);
            extra = 1;
        } else if ((lead & 0xF0) == 0xE0) {
            value = static_cast<char32_t>(lead & 0x0F);
            extra = 2;
        } else if ((lead & 0xF8) == 0xF0) {
            value = static_cast<char32_t>(lead & 0x07);
            extra = 3;
        } else {
            out.push_back(static_cast<char32_t>(0xFFFD));
            ++i;
            continue;
        }

        if (extra > 0 && i + static_cast<std::size_t>(extra) >= text.size()) {
            out.push_back(static_cast<char32_t>(0xFFFD));
            ++i;
            continue;
        }

        bool valid = true;
        for (int k = 1; k <= extra; ++k) {
            const unsigned char next = static_cast<unsigned char>(text[i + static_cast<std::size_t>(k)]);
            if ((next & 0xC0) != 0x80) {
                valid = false;
                break;
            }
            value = (value << 6) | static_cast<char32_t>(next & 0x3F);
        }
        if (!valid) {
            out.push_back(static_cast<char32_t>(0xFFFD));
            ++i;
            continue;
        }
        out.push_back(value);
        i += static_cast<std::size_t>(extra) + 1u;
    }
    return out;
}

// ============================================================
//  TtfFont
// ============================================================
std::uint16_t TtfFont::read16(std::size_t offset) const
{
    if (offset + 2 > data_.size()) { return 0; }
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(data_[offset]) << 8) |
                                      static_cast<std::uint16_t>(data_[offset + 1]));
}

std::int16_t TtfFont::readSigned16(std::size_t offset) const
{
    return static_cast<std::int16_t>(read16(offset));
}

std::uint32_t TtfFont::read32(std::size_t offset) const
{
    if (offset + 4 > data_.size()) { return 0; }
    return (static_cast<std::uint32_t>(data_[offset]) << 24) |
           (static_cast<std::uint32_t>(data_[offset + 1]) << 16) |
           (static_cast<std::uint32_t>(data_[offset + 2]) << 8) |
           static_cast<std::uint32_t>(data_[offset + 3]);
}

void TtfFont::clear()
{
    data_.clear();
    cmapOffset_ = 0;
    cmapLength_ = 0;
    hmtxOffset_ = 0;
    hmtxLength_ = 0;
    unitsPerEm_ = 0;
    numGlyphs_ = 0;
    ascender_ = 0;
    descender_ = 0;
    lineGap_ = 0;
    numberOfHMetrics_ = 0;
    loaded_ = false;
}

bool TtfFont::load(const std::vector<std::uint8_t>& bytes)
{
    clear();
    lastError_.clear();
    data_ = bytes;

    auto fail = [this](const std::string& message) {
        lastError_ = message;
        data_.clear();
        cmapOffset_ = 0;
        cmapLength_ = 0;
        hmtxOffset_ = 0;
        hmtxLength_ = 0;
        unitsPerEm_ = 0;
        numGlyphs_ = 0;
        ascender_ = 0;
        descender_ = 0;
        lineGap_ = 0;
        numberOfHMetrics_ = 0;
        loaded_ = false;
        return false;
    };

    // ---- sfnt header ----
    if (data_.size() < 12) {
        return fail("TTF: file bahut chhoti hai (12 byte se kam)");
    }
    const std::uint32_t sfnt = read32(0);
    if (sfnt != 0x00010000u && sfnt != 0x74727565u && sfnt != 0x4F54544Fu) {
        return fail("TTF: sfnt version pehchaani nahi (0x00010000 / 'true' / 'OTTO' chahiye)");
    }
    const int numTables = static_cast<int>(read16(4));
    if (numTables <= 0) {
        return fail("TTF: table directory khaali hai (numTables == 0)");
    }
    if (12u + static_cast<std::size_t>(numTables) * 16u > data_.size()) {
        return fail("TTF: table directory file ke bahar chala jaata hai");
    }

    struct TableRecord {
        std::string tag;
        std::size_t offset = 0;
        std::size_t length = 0;
    };
    std::vector<TableRecord> tables;
    tables.reserve(static_cast<std::size_t>(numTables));
    for (int i = 0; i < numTables; ++i) {
        const std::size_t record = 12u + static_cast<std::size_t>(i) * 16u;
        TableRecord table;
        table.tag.assign(reinterpret_cast<const char*>(data_.data() + record), 4);
        table.offset = read32(record + 8);
        table.length = read32(record + 12);
        if (table.offset > data_.size() || table.length > data_.size() - table.offset) {
            return fail("TTF: table '" + table.tag + "' file ke bahar hai");
        }
        tables.push_back(table);
    }

    auto findTable = [&tables](const char* tag) -> const TableRecord* {
        for (const TableRecord& table : tables) {
            if (table.tag == tag) { return &table; }
        }
        return nullptr;
    };

    // ---- head: unitsPerEm ----
    const TableRecord* head = findTable("head");
    if (head == nullptr) { return fail("TTF: 'head' table nahi mila"); }
    if (head->length < 54) { return fail("TTF: 'head' table 54 byte se chhoti hai"); }
    if (read32(head->offset + 12) != 0x5F0F3CF5u) {
        return fail("TTF: 'head' ka magic number galat hai (0x5F0F3CF5 chahiye)");
    }
    const int unitsPerEm = static_cast<int>(read16(head->offset + 18));
    if (unitsPerEm < 16 || unitsPerEm > 16384) {
        return fail("TTF: 'head' me unitsPerEm 16..16384 ke beech hona chahiye");
    }

    // ---- hhea: ascender / descender / lineGap / numberOfHMetrics ----
    const TableRecord* hhea = findTable("hhea");
    if (hhea == nullptr) { return fail("TTF: 'hhea' table nahi mila"); }
    if (hhea->length < 36) { return fail("TTF: 'hhea' table 36 byte se chhoti hai"); }
    const int ascender = static_cast<int>(readSigned16(hhea->offset + 4));
    const int descender = static_cast<int>(readSigned16(hhea->offset + 6));
    const int lineGap = static_cast<int>(readSigned16(hhea->offset + 8));
    const int numberOfHMetrics = static_cast<int>(read16(hhea->offset + 34));
    if (numberOfHMetrics <= 0) {
        return fail("TTF: 'hhea' me numberOfHMetrics 0 hai");
    }

    // ---- maxp: numGlyphs ----
    const TableRecord* maxp = findTable("maxp");
    if (maxp == nullptr) { return fail("TTF: 'maxp' table nahi mila"); }
    if (maxp->length < 6) { return fail("TTF: 'maxp' table 6 byte se chhoti hai"); }
    const int numGlyphs = static_cast<int>(read16(maxp->offset + 4));
    if (numGlyphs <= 0) { return fail("TTF: 'maxp' me numGlyphs 0 hai"); }

    // ---- hmtx: advance widths ----
    const TableRecord* hmtx = findTable("hmtx");
    if (hmtx == nullptr) { return fail("TTF: 'hmtx' table nahi mila"); }
    const int hMetricsUsed = std::min(numberOfHMetrics, numGlyphs);
    if (hmtx->length < static_cast<std::size_t>(hMetricsUsed) * 4u) {
        return fail("TTF: 'hmtx' table numberOfHMetrics ke liye chhoti hai");
    }

    // ---- cmap: format 4 subtable (BMP) ----
    const TableRecord* cmap = findTable("cmap");
    if (cmap == nullptr) { return fail("TTF: 'cmap' table nahi mila"); }
    if (cmap->length < 4) { return fail("TTF: 'cmap' table 4 byte se chhoti hai"); }

    const int numSubtables = static_cast<int>(read16(cmap->offset + 2));
    std::size_t bestOffset = 0;
    int bestScore = -1;
    for (int i = 0; i < numSubtables; ++i) {
        const std::size_t record = cmap->offset + 4u + static_cast<std::size_t>(i) * 8u;
        if (record + 8u > cmap->offset + cmap->length) { break; }
        const int platform = static_cast<int>(read16(record));
        const int encoding = static_cast<int>(read16(record + 2));
        const std::size_t subtable = read32(record + 4);
        if (subtable + 4u > cmap->length) { continue; }
        if (read16(cmap->offset + subtable) != 4) { continue; }      // sirf format 4

        int score = -1;
        if (platform == 3 && encoding == 1) {
            score = 3;                                              // Windows Unicode BMP
        } else if (platform == 0) {
            score = 2;                                              // Unicode
        } else if (platform == 3 && encoding == 0) {
            score = 1;                                              // Windows Symbol
        }
        if (score > bestScore) {
            bestScore = score;
            bestOffset = cmap->offset + subtable;
        }
    }
    if (bestScore < 0) {
        return fail("TTF: 'cmap' me format 4 (Unicode BMP) subtable nahi mila");
    }

    // format 4 ka dhaancha check karo
    const int cmapLength = static_cast<int>(read16(bestOffset + 2));
    const int segCountX2 = static_cast<int>(read16(bestOffset + 6));
    if (segCountX2 < 2 || (segCountX2 % 2) != 0) {
        return fail("TTF: 'cmap' format 4 me segCountX2 galat hai");
    }
    const int segCount = segCountX2 / 2;
    if (cmapLength < 16 + 8 * segCount) {
        return fail("TTF: 'cmap' format 4 subtable chhota hai (segCount ke hisaab se)");
    }
    if (bestOffset + static_cast<std::size_t>(cmapLength) > data_.size()) {
        return fail("TTF: 'cmap' format 4 subtable file ke bahar hai");
    }

    // sab theek -> state save karo
    unitsPerEm_ = unitsPerEm;
    numGlyphs_ = numGlyphs;
    ascender_ = ascender;
    descender_ = descender;
    lineGap_ = lineGap;
    numberOfHMetrics_ = hMetricsUsed;
    hmtxOffset_ = hmtx->offset;
    hmtxLength_ = hmtx->length;
    cmapOffset_ = bestOffset;
    cmapLength_ = static_cast<std::size_t>(cmapLength);
    loaded_ = true;
    return true;
}

bool TtfFont::loadFile(const std::string& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        clear();
        lastError_ = "TTF: file khuli nahi: " + path;
        return false;
    }
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                                    std::istreambuf_iterator<char>());
    if (bytes.empty()) {
        clear();
        lastError_ = "TTF: file khaali hai: " + path;
        return false;
    }
    return load(bytes);
}

std::uint32_t TtfFont::glyphIndex(char32_t codepoint) const
{
    if (!loaded_ || cmapOffset_ == 0 || codepoint > 0xFFFF) { return 0; }

    const std::uint32_t cp = static_cast<std::uint32_t>(codepoint);
    const std::size_t base = cmapOffset_;
    const int segCount = static_cast<int>(read16(base + 6)) / 2;
    const std::size_t endCodeOffset = base + 14u;
    const std::size_t startCodeOffset = endCodeOffset + static_cast<std::size_t>(segCount) * 2u + 2u;
    const std::size_t idDeltaOffset = startCodeOffset + static_cast<std::size_t>(segCount) * 2u;
    const std::size_t idRangeOffsetOffset = idDeltaOffset + static_cast<std::size_t>(segCount) * 2u;

    for (int i = 0; i < segCount; ++i) {
        const std::size_t index = static_cast<std::size_t>(i);
        const std::uint32_t end = read16(endCodeOffset + index * 2u);
        if (cp > end) { continue; }

        const std::uint32_t start = read16(startCodeOffset + index * 2u);
        if (cp < start) { return 0; }

        const std::uint32_t delta = read16(idDeltaOffset + index * 2u);
        const std::uint32_t rangeOffset = read16(idRangeOffsetOffset + index * 2u);

        std::uint32_t glyph = 0;
        if (rangeOffset == 0) {
            glyph = (cp + delta) & 0xFFFFu;
        } else {
            const std::size_t at = idRangeOffsetOffset + index * 2u + rangeOffset +
                                   static_cast<std::size_t>(cp - start) * 2u;
            if (at + 2u > base + cmapLength_) { return 0; }
            glyph = read16(at);
            if (glyph != 0) { glyph = (glyph + delta) & 0xFFFFu; }
        }
        if (glyph >= static_cast<std::uint32_t>(numGlyphs_)) { return 0; }
        return glyph;
    }
    return 0;
}

int TtfFont::advanceUnits(std::uint32_t glyphId) const
{
    if (!loaded_ || numberOfHMetrics_ <= 0) { return 0; }
    if (glyphId >= static_cast<std::uint32_t>(numGlyphs_)) { return 0; }

    std::uint32_t index = glyphId;
    if (index >= static_cast<std::uint32_t>(numberOfHMetrics_)) {
        index = static_cast<std::uint32_t>(numberOfHMetrics_ - 1);      // monospace tail
    }
    const std::size_t at = hmtxOffset_ + static_cast<std::size_t>(index) * 4u;
    if (at + 2u > hmtxOffset_ + hmtxLength_) { return 0; }
    return static_cast<int>(read16(at));
}

int TtfFont::advance(char32_t codepoint) const
{
    return advanceUnits(glyphIndex(codepoint));
}

float TtfFont::scaleFor(float sizePx) const
{
    if (!loaded_ || unitsPerEm_ <= 0 || !(sizePx > 0.0f)) { return 0.0f; }
    return sizePx / static_cast<float>(unitsPerEm_);
}

float TtfFont::advanceFor(char32_t codepoint, float sizePx) const
{
    return static_cast<float>(advance(codepoint)) * scaleFor(sizePx);
}

float TtfFont::ascender(float sizePx) const
{
    return static_cast<float>(ascender_) * scaleFor(sizePx);
}

float TtfFont::descender(float sizePx) const
{
    return static_cast<float>(descender_) * scaleFor(sizePx);
}

float TtfFont::lineHeight(float sizePx) const
{
    return static_cast<float>(ascender_ - descender_ + lineGap_) * scaleFor(sizePx);
}

float TtfFont::measureText(const std::string& utf8, float sizePx) const
{
    if (!loaded_) { return 0.0f; }
    const float scale = scaleFor(sizePx);
    if (scale <= 0.0f) { return 0.0f; }

    float total = 0.0f;
    for (const char32_t codepoint : utf8Decode(utf8)) {
        if (codepoint == U'\n') { continue; }
        total += static_cast<float>(advance(codepoint)) * scale;
    }
    return total;
}

} // namespace nova
