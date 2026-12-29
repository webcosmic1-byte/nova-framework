// ============================================================
//  nova::Game font self-check — bitmap text + TTF metrics
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

using namespace nova;

namespace {

constexpr float kEps = 1e-4f;

void push16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>(value & 0xFFu));
}

void push32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>(value & 0xFFu));
}

void patch16(std::vector<std::uint8_t>& out, std::size_t at, std::uint16_t value)
{
    out[at] = static_cast<std::uint8_t>((value >> 8) & 0xFFu);
    out[at + 1] = static_cast<std::uint8_t>(value & 0xFFu);
}

void patch32(std::vector<std::uint8_t>& out, std::size_t at, std::uint32_t value)
{
    out[at] = static_cast<std::uint8_t>((value >> 24) & 0xFFu);
    out[at + 1] = static_cast<std::uint8_t>((value >> 16) & 0xFFu);
    out[at + 2] = static_cast<std::uint8_t>((value >> 8) & 0xFFu);
    out[at + 3] = static_cast<std::uint8_t>(value & 0xFFu);
}

// ============================================================
//  Chhota synthetic TTF — bina kisi font file ke metrics test
//
//  unitsPerEm = 1000, 4 glyphs, ascender 800, descender -200,
//  lineGap 100, 3 hMetrics (aakhri glyph unhi ka advance use karta hai)
//    glyph 0 (.notdef) = 500
//    glyph 1 ('A')     = 600
//    glyph 2 ('B')     = 700
//    glyph 3 ('C')     = 700  (numberOfHMetrics ke bahar)
//  cmap format 4: 'A' -> 1, 'B' -> 2 (idDelta), 'C' -> 3 (glyphIdArray)
// ============================================================
struct TtfOptions {
    bool includeMaxp = true;
    bool includeHmtx = true;
    bool badHeadMagic = false;
    bool format4 = true;
};

std::vector<std::uint8_t> buildTtf(const TtfOptions& options)
{
    std::vector<std::uint8_t> head(54, 0);
    patch32(head, 0, 0x00010000u);                                   // version
    patch32(head, 12, options.badHeadMagic ? 0xDEADBEEFu : 0x5F0F3CF5u);
    patch16(head, 18, 1000);                                         // unitsPerEm

    std::vector<std::uint8_t> hhea(36, 0);
    patch32(hhea, 0, 0x00010000u);
    patch16(hhea, 4, 800);                                           // ascender
    patch16(hhea, 6, static_cast<std::uint16_t>(static_cast<std::int16_t>(-200)));   // descender
    patch16(hhea, 8, 100);                                           // lineGap
    patch16(hhea, 34, 3);                                            // numberOfHMetrics

    std::vector<std::uint8_t> maxp(32, 0);
    patch32(maxp, 0, 0x00010000u);
    patch16(maxp, 4, 4);                                             // numGlyphs

    std::vector<std::uint8_t> hmtx;
    push16(hmtx, 500);
    push16(hmtx, 0);
    push16(hmtx, 600);
    push16(hmtx, 0);
    push16(hmtx, 700);
    push16(hmtx, 0);

    std::vector<std::uint8_t> sub;
    if (options.format4) {
        push16(sub, 4);                     // format 4
        push16(sub, 0);                     // length (neeche patch)
        push16(sub, 0);                     // language
        push16(sub, 6);                     // segCountX2 = 3 segments
        push16(sub, 2);                     // searchRange (dummy)
        push16(sub, 0);                     // entrySelector (dummy)
        push16(sub, 0);                     // rangeShift (dummy)
        push16(sub, 66);
        push16(sub, 67);
        push16(sub, 0xFFFF);                // endCode[]
        push16(sub, 0);                     // reservedPad
        push16(sub, 65);
        push16(sub, 67);
        push16(sub, 0xFFFF);                // startCode[]
        push16(sub, 0xFFC0);                // idDelta: 65 + 0xFFC0 = 1
        push16(sub, 0);
        push16(sub, 1);                     // idDelta: 0xFFFF + 1 = 0
        push16(sub, 0);                     // idRangeOffset: segment 0 = seedha delta
        push16(sub, 4);                     // idRangeOffset: segment 1 -> glyphIdArray[0]
        push16(sub, 0);
        push16(sub, 3);                     // glyphIdArray[0] = glyph 3
    } else {
        push16(sub, 6);                     // format 6 — support nahi hai
        push16(sub, 0);
        push16(sub, 0);
        push16(sub, 0);
        push16(sub, 1);
        push16(sub, 0);
    }
    patch16(sub, 2, static_cast<std::uint16_t>(sub.size()));

    std::vector<std::uint8_t> cmap;
    push16(cmap, 0);                        // version
    push16(cmap, 1);                        // numTables
    push16(cmap, 3);                        // platformID
    push16(cmap, 1);                        // encodingID (Unicode BMP)
    push32(cmap, 12);                       // subtable offset
    cmap.insert(cmap.end(), sub.begin(), sub.end());

    struct Table {
        std::string tag;
        std::vector<std::uint8_t> data;
    };
    std::vector<Table> tables;
    tables.push_back({"cmap", cmap});
    tables.push_back({"head", head});
    tables.push_back({"hhea", hhea});
    if (options.includeHmtx) { tables.push_back({"hmtx", hmtx}); }
    if (options.includeMaxp) { tables.push_back({"maxp", maxp}); }

    std::vector<std::uint8_t> out;
    push32(out, 0x00010000u);               // sfnt version
    push16(out, static_cast<std::uint16_t>(tables.size()));
    push16(out, 0);                         // searchRange
    push16(out, 0);                         // entrySelector
    push16(out, 0);                         // rangeShift

    std::size_t offset = 12 + 16 * tables.size();
    std::vector<std::size_t> offsets;
    for (const Table& table : tables) {
        offsets.push_back(offset);
        offset += (table.data.size() + 3u) & ~static_cast<std::size_t>(3u);
    }
    for (std::size_t i = 0; i < tables.size(); ++i) {
        for (const char c : tables[i].tag) { out.push_back(static_cast<std::uint8_t>(c)); }
        push32(out, 0);                                                       // checksum (ignore)
        push32(out, static_cast<std::uint32_t>(offsets[i]));
        push32(out, static_cast<std::uint32_t>(tables[i].data.size()));
    }
    for (const Table& table : tables) {
        out.insert(out.end(), table.data.begin(), table.data.end());
        while (out.size() % 4 != 0) { out.push_back(0); }
    }
    return out;
}

// poora bhara hua (block) glyph
BitmapFont::Glyph blockGlyph()
{
    BitmapFont::Glyph glyph;
    glyph.fill(0xFF);
    return glyph;
}

int bitCount(const BitmapFont::Glyph& glyph)
{
    int count = 0;
    for (const std::uint8_t row : glyph) {
        for (int bit = 0; bit < 8; ++bit) {
            if ((row & (1u << bit)) != 0) { ++count; }
        }
    }
    return count;
}

int countOpaque(const Image& img)
{
    int count = 0;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            if (img.pixel(x, y).a != 0) { ++count; }
        }
    }
    return count;
}

// 'X' = poora bhara block, ' ' = khaali — layout test ke liye
BitmapFont makeBlockFont()
{
    BitmapFont font;
    font.setGlyph('X', blockGlyph());
    BitmapFont::Glyph empty;
    empty.fill(0x00);
    font.setGlyph(' ', empty);
    return font;
}

} // namespace

NOVA_TEST_MAIN("font")

    // ============================================================
    //  BitmapFont — basic glyph data
    // ============================================================
    {
        const BitmapFont& font = BitmapFont::standard();
        NOVA_CHECK_EQ(BitmapFont::kGlyphWidth, 8);
        NOVA_CHECK_EQ(BitmapFont::kGlyphHeight, 8);
        NOVA_CHECK_EQ(BitmapFont::kGlyphCount, 128);
        NOVA_CHECK_EQ(font.advance(), 8);
        NOVA_CHECK_EQ(font.lineSpacing(), 8);
        NOVA_CHECK_TRUE(&font == &BitmapFont::standard());           // ek hi instance

        const BitmapFont::Glyph a = font.glyph('A');
        NOVA_CHECK_GT(bitCount(a), 0);                               // 'A' me kuch to hai

        const BitmapFont::Glyph space = font.glyph(' ');
        NOVA_CHECK_EQ(bitCount(space), 0);                           // space khaali

        const BitmapFont::Glyph question = font.glyph('?');
        NOVA_CHECK_GT(bitCount(question), 0);
        const BitmapFont::Glyph beyond = font.glyph(static_cast<char>(200));   // 127 ke bahar
        NOVA_CHECK_TRUE(beyond == question);                         // '?' wapas milta hai

        NOVA_CHECK_TRUE(font.hasGlyph('A'));
        NOVA_CHECK_TRUE(font.hasGlyph(' '));
        NOVA_CHECK_TRUE(font.hasGlyph(static_cast<char>(127)));
        NOVA_CHECK_FALSE(font.hasGlyph(static_cast<char>(200)));

        // ek hi font ki do copy same data deti hain
        const BitmapFont copy;
        NOVA_CHECK_TRUE(copy.glyph('M') == font.glyph('M'));
    }

    // ============================================================
    //  BitmapFont — setGlyph / resetGlyphs / spacing
    // ============================================================
    {
        BitmapFont font;
        NOVA_CHECK_LT(bitCount(font.glyph('X')), 64);                // built-in glyph block nahi hai
        font.setGlyph('X', blockGlyph());
        NOVA_CHECK_EQ(bitCount(font.glyph('X')), 64);
        font.setGlyph(static_cast<char>(200), blockGlyph());          // range ke bahar -> ignore
        NOVA_CHECK_TRUE(font.glyph(static_cast<char>(200)) == font.glyph('?'));

        font.setAdvance(6);
        NOVA_CHECK_EQ(font.advance(), 6);
        NOVA_CHECK_EQ(font.measureText("abc").width, 18);
        // header ka wada: 1..64 ke bahar ka value clamp hota hai (ignore nahi)
        font.setAdvance(0);
        NOVA_CHECK_EQ(font.advance(), 1);
        font.setAdvance(1000);
        NOVA_CHECK_EQ(font.advance(), 64);
        font.setAdvance(-5);
        NOVA_CHECK_EQ(font.advance(), 1);
        font.setAdvance(8);

        font.setLineSpacing(12);
        NOVA_CHECK_EQ(font.lineSpacing(), 12);
        NOVA_CHECK_EQ(font.measureText("a\nb").height, 24);
        font.setLineSpacing(-1);
        NOVA_CHECK_EQ(font.lineSpacing(), 1);
        font.setLineSpacing(100);
        NOVA_CHECK_EQ(font.lineSpacing(), 64);
        font.setLineSpacing(8);
        NOVA_CHECK_EQ(font.lineSpacing(), 8);

        font.resetGlyphs();
        NOVA_CHECK_EQ(font.advance(), 8);
        NOVA_CHECK_EQ(font.lineSpacing(), 8);
        NOVA_CHECK_TRUE(font.glyph('X') == BitmapFont().glyph('X'));
    }

    // ============================================================
    //  BitmapFont — measureText / lineCount
    // ============================================================
    {
        const BitmapFont& font = BitmapFont::standard();

        const BitmapFont::TextSize empty = font.measureText("");
        NOVA_CHECK_EQ(empty.width, 0);
        NOVA_CHECK_EQ(empty.height, 8);                              // khaali text = ek line

        NOVA_CHECK_EQ(font.measureText("Hello").width, 40);          // 5 * 8
        NOVA_CHECK_EQ(font.measureText("Hello").height, 8);
        NOVA_CHECK_EQ(font.measureWidth("Hello"), 40);
        NOVA_CHECK_EQ(font.measureHeight("Hello"), 8);

        // do line — sabse lambi line ki chaudai
        const BitmapFont::TextSize two = font.measureText("ab\ncdef");
        NOVA_CHECK_EQ(two.width, 32);                                // "cdef" = 4 * 8
        NOVA_CHECK_EQ(two.height, 16);
        NOVA_CHECK_EQ(font.measureText("abcd\nef").width, 32);       // pehli line lambi

        NOVA_CHECK_EQ(BitmapFont::lineCount(""), 1);
        NOVA_CHECK_EQ(BitmapFont::lineCount("a"), 1);
        NOVA_CHECK_EQ(BitmapFont::lineCount("a\nb"), 2);
        NOVA_CHECK_EQ(BitmapFont::lineCount("a\nb\nc"), 3);
        NOVA_CHECK_EQ(BitmapFont::lineCount("a\n"), 2);
        NOVA_CHECK_EQ(font.measureText("a\nb\nc").height, 24);
    }

    // ============================================================
    //  BitmapFont — drawText / drawGlyph
    // ============================================================
    {
        const BitmapFont& font = BitmapFont::standard();
        const BitmapFont block = makeBlockFont();

        // ek glyph jitne pixel
        Canvas canvas(16, 16);
        font.drawGlyph(canvas, 'A', 0, 0, kWhite);
        NOVA_CHECK_EQ(countOpaque(canvas.image()), bitCount(font.glyph('A')));

        // space se kuch nahi banta
        Canvas spaceCanvas(16, 16);
        font.drawGlyph(spaceCanvas, ' ', 0, 0, kWhite);
        NOVA_CHECK_EQ(countOpaque(spaceCanvas.image()), 0);

        // do akshar — dono ke bits
        Canvas pair(24, 16);
        const int lines = font.drawText(pair, "AB", 0, 0, kWhite);
        NOVA_CHECK_EQ(lines, 1);
        const int expected = bitCount(font.glyph('A')) + bitCount(font.glyph('B'));
        NOVA_CHECK_EQ(countOpaque(pair.image()), expected);

        // rang badalne se bhi wahi rang
        Canvas coloured(16, 16);
        font.drawGlyph(coloured, 'A', 0, 0, Rgba(255, 0, 0, 255));
        int redPixels = 0;
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                if (coloured.pixel(x, y) == Rgba(255, 0, 0, 255)) { ++redPixels; }
            }
        }
        NOVA_CHECK_EQ(redPixels, bitCount(font.glyph('A')));

        // alpha 128 wala rang transparent canvas par
        Canvas alpha(16, 16);
        block.drawGlyph(alpha, 'X', 0, 0, Rgba(255, 255, 255, 128));
        NOVA_CHECK_EQ(alpha.pixel(0, 0).a, 128);
        NOVA_CHECK_EQ(alpha.pixel(7, 7).a, 128);

        // alpha 0 -> kuch nahi
        Canvas invisible(16, 16);
        font.drawGlyph(invisible, 'A', 0, 0, Rgba(255, 255, 255, 0));
        NOVA_CHECK_EQ(countOpaque(invisible.image()), 0);

        // '\n' se nayi line
        Canvas twoLines(24, 24);
        NOVA_CHECK_EQ(block.drawText(twoLines, "X\nX", 0, 0, kWhite), 2);
        NOVA_CHECK_EQ(countOpaque(twoLines.image()), 128);           // 2 * 64
        NOVA_CHECK_TRUE(twoLines.pixel(0, 0).a == 255);
        NOVA_CHECK_TRUE(twoLines.pixel(0, 8).a == 255);              // doosri line y = 8
        NOVA_CHECK_TRUE(twoLines.pixel(0, 7).a == 255);
        NOVA_CHECK_TRUE(twoLines.pixel(0, 16).a == 0);

        // tab space ki tarah
        Canvas tabCanvas(32, 8);
        block.drawText(tabCanvas, "X\tX", 0, 0, kWhite);
        NOVA_CHECK_EQ(countOpaque(tabCanvas.image()), 128);
        NOVA_CHECK_EQ(block.measureText("X\tX").width, 24);
        NOVA_CHECK_TRUE(tabCanvas.pixel(0, 0).a == 255);
        NOVA_CHECK_TRUE(tabCanvas.pixel(8, 0).a == 0);               // tab = khaali
        NOVA_CHECK_TRUE(tabCanvas.pixel(16, 0).a == 255);

        // canvas ke bahar clip — crash nahi
        Canvas edge(8, 8);
        block.drawGlyph(edge, 'X', -4, -4, kWhite);
        NOVA_CHECK_EQ(countOpaque(edge.image()), 16);                // 4x4 hissa dikha
        NOVA_CHECK_TRUE(edge.pixel(3, 3).a == 255);
        NOVA_CHECK_TRUE(edge.pixel(4, 4).a == 0);

        Canvas outside(8, 8);
        block.drawGlyph(outside, 'X', 100, 100, kWhite);
        block.drawGlyph(outside, 'X', -100, -100, kWhite);
        NOVA_CHECK_EQ(countOpaque(outside.image()), 0);

        // khaali canvas par draw — kuch nahi
        Canvas emptyCanvas;
        NOVA_CHECK_EQ(block.drawText(emptyCanvas, "X", 0, 0, kWhite), 1);
        NOVA_CHECK_TRUE(emptyCanvas.empty());

        // drawText ka return = lines
        Canvas three(32, 32);
        NOVA_CHECK_EQ(block.drawText(three, "X\nX\nX", 0, 0, kWhite), 3);
        NOVA_CHECK_EQ(block.drawText(three, "", 0, 0, kWhite), 1);
    }

    // ============================================================
    //  BitmapFont — alignment
    // ============================================================
    {
        const BitmapFont block = makeBlockFont();

        // Left: x = left edge
        Canvas left(80, 8);
        block.drawText(left, "XX", 10, 0, kWhite, BitmapFont::Align::Left);
        NOVA_CHECK_TRUE(left.pixel(10, 0).a == 255);
        NOVA_CHECK_TRUE(left.pixel(25, 0).a == 255);
        NOVA_CHECK_TRUE(left.pixel(9, 0).a == 0);
        NOVA_CHECK_TRUE(left.pixel(26, 0).a == 0);
        NOVA_CHECK_EQ(countOpaque(left.image()), 128);

        // Center: x = beech
        Canvas centre(80, 8);
        block.drawText(centre, "XX", 40, 0, kWhite, BitmapFont::Align::Center);
        NOVA_CHECK_TRUE(centre.pixel(31, 0).a == 0);
        NOVA_CHECK_TRUE(centre.pixel(32, 0).a == 255);
        NOVA_CHECK_TRUE(centre.pixel(47, 0).a == 255);
        NOVA_CHECK_TRUE(centre.pixel(48, 0).a == 0);
        NOVA_CHECK_EQ(countOpaque(centre.image()), 128);

        // Right: x = right edge
        Canvas right(80, 8);
        block.drawText(right, "XX", 80, 0, kWhite, BitmapFont::Align::Right);
        NOVA_CHECK_TRUE(right.pixel(63, 0).a == 0);
        NOVA_CHECK_TRUE(right.pixel(64, 0).a == 255);
        NOVA_CHECK_TRUE(right.pixel(79, 0).a == 255);
        NOVA_CHECK_EQ(countOpaque(right.image()), 128);

        // align har line par lagta hai
        Canvas perLine(80, 16);
        block.drawText(perLine, "X\nXX", 80, 0, kWhite, BitmapFont::Align::Right);
        NOVA_CHECK_TRUE(perLine.pixel(72, 0).a == 255);              // pehli line "X" = 8 px
        NOVA_CHECK_TRUE(perLine.pixel(64, 8).a == 255);              // doosri line "XX" = 16 px
        NOVA_CHECK_TRUE(perLine.pixel(63, 8).a == 0);
    }

    // ============================================================
    //  BitmapFont — drawTextWrapped
    // ============================================================
    {
        const BitmapFont block = makeBlockFont();

        // maxWidth = 40 -> 5 akshar per line
        Canvas wrap(48, 40);
        const int lines = block.drawTextWrapped(wrap, "XX XX XX", 0, 0, 40, kWhite);
        NOVA_CHECK_EQ(lines, 2);                                     // "XX XX" + "XX"
        NOVA_CHECK_TRUE(wrap.pixel(0, 0).a == 255);
        NOVA_CHECK_TRUE(wrap.pixel(39, 0).a == 255);
        NOVA_CHECK_TRUE(wrap.pixel(40, 0).a == 0);                   // pehli line yahin khatam
        NOVA_CHECK_TRUE(wrap.pixel(0, 8).a == 255);                  // doosri line
        NOVA_CHECK_TRUE(wrap.pixel(15, 8).a == 255);
        NOVA_CHECK_TRUE(wrap.pixel(16, 8).a == 0);
        NOVA_CHECK_TRUE(wrap.pixel(0, 16).a == 0);                   // teesri line nahi hai
        NOVA_CHECK_EQ(countOpaque(wrap.image()), 6 * 64);              // 4 + 2 bhare akshar

        // ek hi lamba shabd -> letter-by-letter toota
        Canvas longWord(48, 40);
        const int wordLines = block.drawTextWrapped(longWord, "XXXXXXXXXX", 0, 0, 40, kWhite);
        NOVA_CHECK_EQ(wordLines, 2);
        NOVA_CHECK_TRUE(longWord.pixel(39, 0).a == 255);
        NOVA_CHECK_TRUE(longWord.pixel(40, 0).a == 0);
        NOVA_CHECK_TRUE(longWord.pixel(0, 8).a == 255);
        NOVA_CHECK_TRUE(longWord.pixel(39, 8).a == 255);
        NOVA_CHECK_EQ(countOpaque(longWord.image()), 10 * 64);

        // sab kuch ek line me aa jaye
        Canvas oneLine(48, 24);
        NOVA_CHECK_EQ(block.drawTextWrapped(oneLine, "XX XX", 0, 0, 80, kWhite), 1);
        NOVA_CHECK_TRUE(oneLine.pixel(0, 0).a == 255);
        NOVA_CHECK_TRUE(oneLine.pixel(0, 8).a == 0);

        // maxWidth <= 0 -> normal draw
        Canvas noWrap(48, 24);
        NOVA_CHECK_EQ(block.drawTextWrapped(noWrap, "XX XX XX", 0, 0, 0, kWhite), 1);
        NOVA_CHECK_TRUE(noWrap.pixel(0, 0).a == 255);
        NOVA_CHECK_TRUE(noWrap.pixel(0, 8).a == 0);
        NOVA_CHECK_EQ(block.drawTextWrapped(noWrap, "X", 0, 0, -5, kWhite), 1);

        // '\n' bhi wrap ke saath chalta hai
        Canvas newline(48, 40);
        const int newlineLines = block.drawTextWrapped(newline, "XX\nXX XX", 0, 0, 40, kWhite);
        NOVA_CHECK_EQ(newlineLines, 2);
        NOVA_CHECK_TRUE(newline.pixel(0, 0).a == 255);
        NOVA_CHECK_TRUE(newline.pixel(0, 8).a == 255);
        NOVA_CHECK_TRUE(newline.pixel(0, 16).a == 0);

        // khaali text -> ek khaali line
        Canvas emptyText(48, 16);
        NOVA_CHECK_EQ(block.drawTextWrapped(emptyText, "", 0, 0, 40, kWhite), 1);
        NOVA_CHECK_EQ(countOpaque(emptyText.image()), 0);

        // align ke saath wrap
        Canvas aligned(80, 24);
        block.drawTextWrapped(aligned, "XX XX", 80, 0, 40, kWhite, BitmapFont::Align::Right);
        NOVA_CHECK_TRUE(aligned.pixel(64, 0).a == 255);              // "XX XX" = 40 px -> 40..79
        NOVA_CHECK_TRUE(aligned.pixel(79, 0).a == 255);
        NOVA_CHECK_TRUE(aligned.pixel(39, 0).a == 0);
    }

    // ============================================================
    //  utf8Decode
    // ============================================================
    {
        NOVA_CHECK_EQ(static_cast<long long>(utf8Decode("").size()), 0);

        const std::vector<char32_t> ascii = utf8Decode("AB");
        NOVA_CHECK_EQ(static_cast<long long>(ascii.size()), 2);
        NOVA_CHECK_EQ(static_cast<long long>(ascii[0]), 65);
        NOVA_CHECK_EQ(static_cast<long long>(ascii[1]), 66);

        const std::vector<char32_t> twoByte = utf8Decode("\xC3\xA9");            // é = U+00E9
        NOVA_CHECK_EQ(static_cast<long long>(twoByte.size()), 1);
        NOVA_CHECK_EQ(static_cast<long long>(twoByte[0]), 0xE9);

        const std::vector<char32_t> threeByte = utf8Decode("\xE2\x82\xAC");      // € = U+20AC
        NOVA_CHECK_EQ(static_cast<long long>(threeByte.size()), 1);
        NOVA_CHECK_EQ(static_cast<long long>(threeByte[0]), 0x20AC);

        const std::vector<char32_t> fourByte = utf8Decode("\xF0\x9F\x98\x80");   // 😀 = U+1F600
        NOVA_CHECK_EQ(static_cast<long long>(fourByte.size()), 1);
        NOVA_CHECK_EQ(static_cast<long long>(fourByte[0]), 0x1F600);

        const std::vector<char32_t> invalid = utf8Decode("\xFF");
        NOVA_CHECK_EQ(static_cast<long long>(invalid.size()), 1);
        NOVA_CHECK_EQ(static_cast<long long>(invalid[0]), 0xFFFD);

        const std::vector<char32_t> truncated = utf8Decode("\xE2\x82");
        NOVA_CHECK_EQ(static_cast<long long>(truncated.size()), 2);     // dono byte galat -> 2 replacement
        NOVA_CHECK_EQ(static_cast<long long>(truncated[0]), 0xFFFD);
        NOVA_CHECK_EQ(static_cast<long long>(truncated[1]), 0xFFFD);

        const std::vector<char32_t> mixed = utf8Decode("A\xFF" "B");
        NOVA_CHECK_EQ(static_cast<long long>(mixed.size()), 3);
        NOVA_CHECK_EQ(static_cast<long long>(mixed[0]), 65);
        NOVA_CHECK_EQ(static_cast<long long>(mixed[1]), 0xFFFD);
        NOVA_CHECK_EQ(static_cast<long long>(mixed[2]), 66);
    }

    // ============================================================
    //  TtfFont — load + raw metrics
    // ============================================================
    {
        const std::vector<std::uint8_t> bytes = buildTtf(TtfOptions());

        TtfFont font;
        NOVA_CHECK_FALSE(font.loaded());
        NOVA_CHECK_EQ(font.unitsPerEm(), 0);
        NOVA_CHECK_EQ(font.numGlyphs(), 0);
        NOVA_CHECK_EQ(font.glyphIndex(U'A'), 0);
        NOVA_CHECK_EQ(font.advanceUnits(1), 0);
        NOVA_CHECK_NEAR(font.scaleFor(16.0f), 0.0f, kEps);
        NOVA_CHECK_NEAR(font.measureText("AB", 16.0f), 0.0f, kEps);

        NOVA_CHECK_TRUE(font.load(bytes));
        NOVA_CHECK_TRUE(font.loaded());
        NOVA_CHECK_STR_EQ(font.lastError(), "");
        NOVA_CHECK_EQ(font.unitsPerEm(), 1000);
        NOVA_CHECK_EQ(font.numGlyphs(), 4);
        NOVA_CHECK_EQ(font.ascenderUnits(), 800);
        NOVA_CHECK_EQ(font.descenderUnits(), -200);
        NOVA_CHECK_EQ(font.lineGapUnits(), 100);
        NOVA_CHECK_EQ(font.numberOfHMetrics(), 3);
    }

    // ============================================================
    //  TtfFont — cmap (format 4) + advance widths
    // ============================================================
    {
        TtfFont font;
        NOVA_CHECK_TRUE(font.load(buildTtf(TtfOptions())));

        NOVA_CHECK_EQ(font.glyphIndex(U'A'), 1);                     // idDelta wala segment
        NOVA_CHECK_EQ(font.glyphIndex(U'B'), 2);
        NOVA_CHECK_EQ(font.glyphIndex(U'C'), 3);                     // glyphIdArray wala segment
        NOVA_CHECK_EQ(font.glyphIndex(U'Z'), 0);                     // cmap me nahi
        NOVA_CHECK_EQ(font.glyphIndex(U'a'), 0);
        NOVA_CHECK_EQ(font.glyphIndex(0), 0);
        NOVA_CHECK_EQ(font.glyphIndex(0x20AC), 0);                   // BMP me hai par font me nahi
        NOVA_CHECK_EQ(font.glyphIndex(0x1F600), 0);                  // BMP ke bahar

        NOVA_CHECK_TRUE(font.hasGlyph(U'A'));
        NOVA_CHECK_TRUE(font.hasGlyph(U'C'));
        NOVA_CHECK_FALSE(font.hasGlyph(U'Z'));
        NOVA_CHECK_FALSE(font.hasGlyph(0x1F600));

        NOVA_CHECK_EQ(font.advance(U'A'), 600);
        NOVA_CHECK_EQ(font.advance(U'B'), 700);
        NOVA_CHECK_EQ(font.advance(U'C'), 700);                      // numberOfHMetrics ke bahar -> aakhri
        NOVA_CHECK_EQ(font.advance(U'Z'), 500);                      // .notdef (glyph 0)

        NOVA_CHECK_EQ(font.advanceUnits(0), 500);
        NOVA_CHECK_EQ(font.advanceUnits(1), 600);
        NOVA_CHECK_EQ(font.advanceUnits(2), 700);
        NOVA_CHECK_EQ(font.advanceUnits(3), 700);
        NOVA_CHECK_EQ(font.advanceUnits(4), 0);                      // numGlyphs ke bahar
        NOVA_CHECK_EQ(font.advanceUnits(999), 0);
    }

    // ============================================================
    //  TtfFont — pixel size helpers
    // ============================================================
    {
        TtfFont font;
        NOVA_CHECK_TRUE(font.load(buildTtf(TtfOptions())));

        NOVA_CHECK_NEAR(font.scaleFor(16.0f), 0.016f, kEps);
        NOVA_CHECK_NEAR(font.scaleFor(1000.0f), 1.0f, kEps);
        NOVA_CHECK_NEAR(font.scaleFor(0.0f), 0.0f, kEps);
        NOVA_CHECK_NEAR(font.scaleFor(-5.0f), 0.0f, kEps);

        NOVA_CHECK_NEAR(font.advanceFor(U'A', 16.0f), 9.6f, kEps);
        NOVA_CHECK_NEAR(font.advanceFor(U'B', 16.0f), 11.2f, kEps);
        NOVA_CHECK_NEAR(font.advanceFor(U'A', 1000.0f), 600.0f, kEps);
        NOVA_CHECK_NEAR(font.advanceFor(U'A', 0.0f), 0.0f, kEps);

        NOVA_CHECK_NEAR(font.ascender(16.0f), 12.8f, kEps);
        NOVA_CHECK_NEAR(font.descender(16.0f), -3.2f, kEps);
        NOVA_CHECK_NEAR(font.lineHeight(16.0f), 17.6f, kEps);        // (800 + 200 + 100) * 0.016
        NOVA_CHECK_NEAR(font.ascender(0.0f), 0.0f, kEps);

        NOVA_CHECK_NEAR(font.measureText("AB", 16.0f), 20.8f, kEps);
        NOVA_CHECK_NEAR(font.measureText("A", 16.0f), 9.6f, kEps);
        NOVA_CHECK_NEAR(font.measureText("", 16.0f), 0.0f, kEps);
        NOVA_CHECK_NEAR(font.measureText("A\nB", 16.0f), 20.8f, kEps);          // '\n' width me nahi
        NOVA_CHECK_NEAR(font.measureText("AZ", 16.0f), 17.6f, kEps);            // Z -> .notdef = 500
        NOVA_CHECK_NEAR(font.measureText("A", 0.0f), 0.0f, kEps);
        NOVA_CHECK_NEAR(font.measureText("A\xC3\xA9", 16.0f), 17.6f, kEps);     // é -> .notdef
    }

    // ============================================================
    //  TtfFont — galat input
    // ============================================================
    {
        TtfFont font;

        // khaali
        NOVA_CHECK_FALSE(font.load(std::vector<std::uint8_t>()));
        NOVA_CHECK_FALSE(font.loaded());
        NOVA_CHECK_FALSE(font.lastError().empty());

        // kachra
        const std::string garbage = "ye koi font file nahi hai, sirf kachra bytes hain";
        const std::vector<std::uint8_t> garbageBytes(garbage.begin(), garbage.end());
        NOVA_CHECK_FALSE(font.load(garbageBytes));
        NOVA_CHECK_FALSE(font.loaded());
        NOVA_CHECK_FALSE(font.lastError().empty());
        NOVA_CHECK_EQ(font.unitsPerEm(), 0);
        NOVA_CHECK_EQ(font.glyphIndex(U'A'), 0);
        NOVA_CHECK_NEAR(font.measureText("AB", 16.0f), 0.0f, kEps);

        // adhoora valid file
        const std::vector<std::uint8_t> valid = buildTtf(TtfOptions());
        std::vector<std::uint8_t> truncated(valid.begin(), valid.begin() + 20);
        NOVA_CHECK_FALSE(font.load(truncated));
        NOVA_CHECK_FALSE(font.lastError().empty());

        // table file ke bahar (length badha di)
        std::vector<std::uint8_t> outOfRange = valid;
        patch32(outOfRange, 12 + 8, 0x00FFFFFFu);                    // pehla table ka offset
        NOVA_CHECK_FALSE(font.load(outOfRange));
        NOVA_CHECK_FALSE(font.lastError().empty());

        // head ka magic galat
        TtfOptions badMagic;
        badMagic.badHeadMagic = true;
        NOVA_CHECK_FALSE(font.load(buildTtf(badMagic)));
        NOVA_CHECK_FALSE(font.lastError().empty());

        // maxp nahi hai
        TtfOptions noMaxp;
        noMaxp.includeMaxp = false;
        NOVA_CHECK_FALSE(font.load(buildTtf(noMaxp)));
        NOVA_CHECK_FALSE(font.loaded());

        // hmtx nahi hai
        TtfOptions noHmtx;
        noHmtx.includeHmtx = false;
        NOVA_CHECK_FALSE(font.load(buildTtf(noHmtx)));
        NOVA_CHECK_FALSE(font.loaded());

        // cmap me format 4 nahi
        TtfOptions noFormat4;
        noFormat4.format4 = false;
        NOVA_CHECK_FALSE(font.load(buildTtf(noFormat4)));
        NOVA_CHECK_FALSE(font.loaded());
        NOVA_CHECK_FALSE(font.lastError().empty());

        // fail ke baad wapas theek file -> chal jaata hai
        NOVA_CHECK_TRUE(font.load(valid));
        NOVA_CHECK_TRUE(font.loaded());
        NOVA_CHECK_EQ(font.glyphIndex(U'A'), 1);

        // clear()
        font.clear();
        NOVA_CHECK_FALSE(font.loaded());
        NOVA_CHECK_EQ(font.unitsPerEm(), 0);
        NOVA_CHECK_EQ(font.glyphIndex(U'A'), 0);
        NOVA_CHECK_EQ(font.advance(U'A'), 0);
        NOVA_CHECK_NEAR(font.lineHeight(16.0f), 0.0f, kEps);

        // file jo hai hi nahi
        NOVA_CHECK_FALSE(font.loadFile("nova_aisi_file_nahi_hai_12345.ttf"));
        NOVA_CHECK_FALSE(font.lastError().empty());
    }

    // ============================================================
    //  TtfFont — loadFile (asli file se)
    // ============================================================
    {
        const std::vector<std::uint8_t> bytes = buildTtf(TtfOptions());
        const std::string path = "nova_font_test_tmp.ttf";
        {
            std::ofstream out(path, std::ios::binary);
            out.write(reinterpret_cast<const char*>(bytes.data()),
                      static_cast<std::streamsize>(bytes.size()));
        }

        TtfFont font;
        NOVA_CHECK_TRUE(font.loadFile(path));
        NOVA_CHECK_TRUE(font.loaded());
        NOVA_CHECK_EQ(font.unitsPerEm(), 1000);
        NOVA_CHECK_EQ(font.glyphIndex(U'A'), 1);
        NOVA_CHECK_NEAR(font.measureText("AB", 16.0f), 20.8f, kEps);

        // khaali file
        const std::string emptyPath = "nova_font_test_empty.ttf";
        {
            std::ofstream out(emptyPath, std::ios::binary);
        }
        TtfFont emptyFont;
        NOVA_CHECK_FALSE(emptyFont.loadFile(emptyPath));
        NOVA_CHECK_FALSE(emptyFont.loaded());
        NOVA_CHECK_FALSE(emptyFont.lastError().empty());

        std::remove(path.c_str());
        std::remove(emptyPath.c_str());
    }

    // ============================================================
    //  Dono saath: TTF se text ki width, bitmap se drawing
    // ============================================================
    {
        TtfFont ttf;
        NOVA_CHECK_TRUE(ttf.load(buildTtf(TtfOptions())));

        const BitmapFont& bitmap = BitmapFont::standard();
        const int bitmapWidth = bitmap.measureText("AB").width;       // 16 px
        NOVA_CHECK_EQ(bitmapWidth, 16);

        const float ttfWidth = ttf.measureText("AB", 16.0f);          // 20.8 px
        NOVA_CHECK_NEAR(ttfWidth, 20.8f, kEps);
        NOVA_CHECK_GT(ttfWidth, 0.0f);

        // canvas par bitmap text draw karke count
        Canvas canvas(32, 16);
        bitmap.drawText(canvas, "AB", 0, 0, kWhite);
        NOVA_CHECK_EQ(countOpaque(canvas.image()),
                      bitCount(bitmap.glyph('A')) + bitCount(bitmap.glyph('B')));
    }

NOVA_TEST_END()
