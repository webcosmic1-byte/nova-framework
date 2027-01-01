// ============================================================
//  nova::Image / nova::Pdf / nova::Xlsx self-check (Section K, chunk 4)
//
//  Sab kuch in-process hai — koi network nahi, koi external file nahi.
// ============================================================

#include <nova/File/FileSystem.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Format/Zip.hpp>
#include <nova/Image.hpp>
#include <nova/Pdf.hpp>
#include <nova/Test.hpp>
#include <nova/Xlsx.hpp>

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

using namespace nova;

namespace {

// 4x4 ka pattern — har pixel ka colour alag
Image makePattern()
{
    Image img(4, 4);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            Image::Color c;
            c.r = static_cast<std::uint8_t>(x * 60);
            c.g = static_cast<std::uint8_t>(y * 60);
            c.b = static_cast<std::uint8_t>(x * 16 + y * 4);
            c.a = static_cast<std::uint8_t>(255 - x * 10);
            img.setPixel(x, y, c);
        }
    }
    return img;
}

bool samePixels(const Image& a, const Image& b)
{
    if (a.width != b.width || a.height != b.height) return false;
    if (a.pixels.size() != b.pixels.size()) return false;
    for (std::size_t i = 0; i < a.pixels.size(); ++i) {
        if (a.pixels[i] != b.pixels[i]) return false;
    }
    return true;
}

// BMP / PPM me alpha nahi hota — sirf RGB compare karte hain
bool sameRgb(const Image& a, const Image& b)
{
    if (a.width != b.width || a.height != b.height) return false;
    if (a.pixels.size() != b.pixels.size()) return false;
    for (std::size_t i = 0; i < a.pixelCount(); ++i) {
        for (int c = 0; c < 3; ++c) {
            if (a.pixels[i * 4 + static_cast<std::size_t>(c)] != b.pixels[i * 4 + static_cast<std::size_t>(c)]) {
                return false;
            }
        }
        if (b.pixels[i * 4 + 3] != 255) return false;   // alpha 255 ho jata hai
    }
    return true;
}

bool contains(const std::string& haystack, const std::string& needle)
{
    return haystack.find(needle) != std::string::npos;
}

bool startsWith(const std::string& text, const std::string& prefix)
{
    return text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0;
}

bool endsWith(const std::string& text, const std::string& suffix)
{
    return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

} // namespace

NOVA_TEST_MAIN("nova::Image / Pdf / Xlsx (media kit)")

// ============================================================
//  1. Image — pixels, PNG round trip
// ============================================================
{
    const Image img = makePattern();
    NOVA_CHECK_EQ(img.width, 4);
    NOVA_CHECK_EQ(img.height, 4);
    NOVA_CHECK_EQ(img.channels, 4);
    NOVA_CHECK_EQ(img.pixelCount(), 16u);

    const Image::Color c = img.getPixel(2, 1);
    NOVA_CHECK_EQ(static_cast<int>(c.r), 120);
    NOVA_CHECK_EQ(static_cast<int>(c.g), 60);
    NOVA_CHECK_EQ(static_cast<int>(c.b), 36);
    NOVA_CHECK_EQ(static_cast<int>(c.a), 235);

    // PNG likho -> padho -> pixels wahi
    const std::string png = img.toPng();
    NOVA_CHECK_TRUE(png.size() > 30u);
    NOVA_CHECK_EQ(static_cast<int>(static_cast<std::uint8_t>(png[0])), 0x89);
    NOVA_CHECK_EQ(png[1], 'P');
    NOVA_CHECK_EQ(png[2], 'N');
    NOVA_CHECK_EQ(png[3], 'G');

    const Image back = Image::load(png);
    NOVA_CHECK_EQ(back.width, 4);
    NOVA_CHECK_EQ(back.height, 4);
    NOVA_CHECK_TRUE(samePixels(img, back));

    // galat data -> ImageError
    NOVA_CHECK_THROWS(Image::load(std::string("ye image nahi hai")));
    const std::string emptyImageBytes;   // MSVC me temporary wala form ambiguous ho sakta hai
    NOVA_CHECK_THROWS(Image::load(emptyImageBytes));

    // bounds ke bahar
    NOVA_CHECK_THROWS(img.getPixel(4, 0));
    NOVA_CHECK_THROWS(img.getPixel(-1, 0));
    Image mutableCopy = img;
    NOVA_CHECK_THROWS(mutableCopy.setPixel(0, 99, c));
}

// ============================================================
//  2. Image — BMP / PPM round trip + base64 + file save/load
// ============================================================
{
    const Image img = makePattern();

    const std::string bmp = img.toBmp();
    NOVA_CHECK_EQ(bmp[0], 'B');
    NOVA_CHECK_EQ(bmp[1], 'M');
    const Image fromBmp = Image::load(bmp);
    NOVA_CHECK_TRUE(sameRgb(img, fromBmp));

    const std::string ppm = img.toPpm();
    NOVA_CHECK_TRUE(startsWith(ppm, "P6\n4 4\n255\n"));
    const Image fromPpm = Image::load(ppm);
    NOVA_CHECK_TRUE(sameRgb(img, fromPpm));

    // P3 (ASCII) bhi padha jata hai
    const std::string p3 = "P3\n2 1\n255\n255 0 0  0 255 0\n";
    const Image ascii = Image::load(p3);
    NOVA_CHECK_EQ(ascii.width, 2);
    NOVA_CHECK_EQ(static_cast<int>(ascii.getPixel(0, 0).r), 255);
    NOVA_CHECK_EQ(static_cast<int>(ascii.getPixel(1, 0).g), 255);

    // base64 PNG
    const std::string b64 = img.toBase64Png();
    NOVA_CHECK_TRUE(!b64.empty());
    const Image fromB64 = Image::fromBase64Png(b64);
    NOVA_CHECK_TRUE(samePixels(img, fromB64));

    // file par save -> wapas load
    TempFile temp("nova-media-");
    NOVA_CHECK_TRUE(img.savePng(temp.path()));
    const Image fromFile = Image::loadFile(temp.path());
    NOVA_CHECK_TRUE(samePixels(img, fromFile));

    // extension se format
    const std::string bmpPath = temp.path() + ".bmp";
    NOVA_CHECK_TRUE(img.save(bmpPath));
    NOVA_CHECK_TRUE(sameRgb(img, Image::loadFile(bmpPath)));
    FileSystem::remove(bmpPath);
    NOVA_CHECK_THROWS(img.save("kuch.xyz"));
}

// ============================================================
//  3. Image — operations (exact pixel values)
// ============================================================
{
    // ---- resize (bilinear) ----
    Image line(2, 1);
    line.setPixel(0, 0, Image::Color{0, 0, 0, 255});
    line.setPixel(1, 0, Image::Color{200, 0, 0, 255});

    const Image wide = line.resize(4, 1);
    NOVA_CHECK_EQ(wide.width, 4);
    NOVA_CHECK_EQ(wide.height, 1);
    NOVA_CHECK_EQ(static_cast<int>(wide.getPixel(0, 0).r), 0);
    NOVA_CHECK_EQ(static_cast<int>(wide.getPixel(1, 0).r), 50);
    NOVA_CHECK_EQ(static_cast<int>(wide.getPixel(2, 0).r), 150);
    NOVA_CHECK_EQ(static_cast<int>(wide.getPixel(3, 0).r), 200);

    // same size -> exact copy
    const Image pattern = makePattern();
    NOVA_CHECK_TRUE(samePixels(pattern, pattern.resize(4, 4)));
    NOVA_CHECK_THROWS(pattern.resize(0, 4));

    // ---- crop ----
    const Image cropped = pattern.crop(1, 1, 2, 2);
    NOVA_CHECK_EQ(cropped.width, 2);
    NOVA_CHECK_EQ(cropped.height, 2);
    NOVA_CHECK_EQ(static_cast<int>(cropped.getPixel(0, 0).r), 60);   // original (1,1)
    NOVA_CHECK_EQ(static_cast<int>(cropped.getPixel(0, 0).g), 60);
    NOVA_CHECK_EQ(static_cast<int>(cropped.getPixel(1, 1).r), 120);   // original (2,2)
    NOVA_CHECK_EQ(static_cast<int>(cropped.getPixel(1, 1).g), 120);
    NOVA_CHECK_THROWS(pattern.crop(0, 0, 0, 2));

    // ---- thumbnail (aspect barqarar, upscale nahi) ----
    const Image big(100, 50, Image::Color{10, 20, 30, 255});
    const Image thumb = big.thumbnail(50, 50);
    NOVA_CHECK_EQ(thumb.width, 50);
    NOVA_CHECK_EQ(thumb.height, 25);
    const Image same = big.thumbnail(200, 200);
    NOVA_CHECK_EQ(same.width, 100);
    NOVA_CHECK_EQ(same.height, 50);

    // ---- rotate90 / flip ----
    Image two(2, 1);
    two.setPixel(0, 0, Image::Color{1, 2, 3, 255});
    two.setPixel(1, 0, Image::Color{4, 5, 6, 255});
    const Image rotated = two.rotate90();
    NOVA_CHECK_EQ(rotated.width, 1);
    NOVA_CHECK_EQ(rotated.height, 2);
    NOVA_CHECK_EQ(static_cast<int>(rotated.getPixel(0, 0).r), 1);
    NOVA_CHECK_EQ(static_cast<int>(rotated.getPixel(0, 1).r), 4);

    const Image flipped = pattern.flipH();
    NOVA_CHECK_EQ(static_cast<int>(flipped.getPixel(0, 0).r), static_cast<int>(pattern.getPixel(3, 0).r));
    const Image flippedV = pattern.flipV();
    NOVA_CHECK_EQ(static_cast<int>(flippedV.getPixel(0, 0).g), static_cast<int>(pattern.getPixel(0, 3).g));

    // ---- grayscale (BT.601 luminance) ----
    Image red(1, 1, Image::Color{255, 0, 0, 255});
    const Image grey = red.grayscale();
    NOVA_CHECK_EQ(static_cast<int>(grey.getPixel(0, 0).r), 76);
    NOVA_CHECK_EQ(static_cast<int>(grey.getPixel(0, 0).g), 76);
    NOVA_CHECK_EQ(static_cast<int>(grey.getPixel(0, 0).b), 76);

    // ---- blur (box, radius 1) ----
    Image three(3, 1);
    three.setPixel(0, 0, Image::Color{0, 0, 0, 255});
    three.setPixel(1, 0, Image::Color{90, 0, 0, 255});
    three.setPixel(2, 0, Image::Color{0, 0, 0, 255});
    const Image blurred = three.blur(1);
    NOVA_CHECK_EQ(static_cast<int>(blurred.getPixel(0, 0).r), 30);
    NOVA_CHECK_EQ(static_cast<int>(blurred.getPixel(1, 0).r), 30);
    NOVA_CHECK_EQ(static_cast<int>(blurred.getPixel(2, 0).r), 30);
    NOVA_CHECK_TRUE(samePixels(three, three.blur(0)));   // radius 0 = kuch nahi

    // ---- fill / paste / blend ----
    Image canvas(4, 4, Image::Color{0, 0, 0, 255});
    Image block(2, 2, Image::Color{255, 255, 255, 255});
    canvas.paste(block, 1, 1);
    NOVA_CHECK_EQ(static_cast<int>(canvas.getPixel(1, 1).r), 255);
    NOVA_CHECK_EQ(static_cast<int>(canvas.getPixel(0, 0).r), 0);
    NOVA_CHECK_EQ(static_cast<int>(canvas.getPixel(2, 2).r), 255);
    NOVA_CHECK_EQ(static_cast<int>(canvas.getPixel(3, 3).r), 0);

    // aadha (opacity 0.5) white over black -> ~128
    Image canvas2(2, 2, Image::Color{0, 0, 0, 255});
    canvas2.blend(block, 0, 0, 0.5);
    const int mixed = static_cast<int>(canvas2.getPixel(0, 0).r);
    NOVA_CHECK_TRUE(mixed >= 127 && mixed <= 128);
    NOVA_CHECK_EQ(static_cast<int>(canvas2.getPixel(0, 0).a), 255);

    // transparent pixel paste -> kuch nahi badalta
    Image clear(2, 2, Image::Color{255, 0, 0, 0});
    canvas2.paste(clear, 0, 0);
    NOVA_CHECK_TRUE(static_cast<int>(canvas2.getPixel(0, 0).r) == mixed);

    // image ke bahar paste -> clip ho jata hai, crash nahi
    NOVA_CHECK_NO_THROW(canvas2.paste(block, 1, 1));
    NOVA_CHECK_EQ(static_cast<int>(canvas2.getPixel(1, 1).r), 255);

    // ---- fill ----
    Image filled(2, 2, Image::Color{1, 2, 3, 255});
    filled.fill(Image::Color{9, 8, 7, 6});
    NOVA_CHECK_EQ(static_cast<int>(filled.getPixel(1, 1).a), 6);
}

// ============================================================
//  4. Image — JPEG sirf likha jata hai
// ============================================================
{
    const Image img = makePattern();
    const std::string jpeg = img.toJpeg(80);
    NOVA_CHECK_TRUE(jpeg.size() > 100u);
    NOVA_CHECK_EQ(static_cast<int>(static_cast<std::uint8_t>(jpeg[0])), 0xFF);
    NOVA_CHECK_EQ(static_cast<int>(static_cast<std::uint8_t>(jpeg[1])), 0xD8);   // SOI
    NOVA_CHECK_EQ(static_cast<int>(static_cast<std::uint8_t>(jpeg[jpeg.size() - 2])), 0xFF);
    NOVA_CHECK_EQ(static_cast<int>(static_cast<std::uint8_t>(jpeg[jpeg.size() - 1])), 0xD9);   // EOI
    NOVA_CHECK_TRUE(contains(jpeg, "JFIF"));

    // JPEG padhna support nahi hai — saaf error
    NOVA_CHECK_THROWS(Image::load(jpeg));

    // quality clamp ho jati hai (0 -> 1, 999 -> 100), crash nahi
    NOVA_CHECK_NO_THROW(img.toJpeg(0));
    NOVA_CHECK_NO_THROW(img.toJpeg(999));
}

// ============================================================
//  5. Pdf — writer
// ============================================================
{
    Pdf doc;
    NOVA_CHECK_EQ(doc.pageCount(), 0);
    NOVA_CHECK_THROWS(doc.bytes());   // page ke bina PDF nahi banti
    NOVA_CHECK_THROWS(doc.text(10, 10, "pehle addPage() karo"));

    NOVA_CHECK_EQ(doc.addPage(), 0);
    doc.setFont(Pdf::Font::Helvetica, 18);
    doc.setTextColor(Pdf::Color{0.0, 0.0, 0.0});
    doc.text(72, 760, "Hello Nova");
    doc.text(72, 740, "a (b) c \\ d");        // escaping
    doc.text(72, 720, "caf\xC3\xA9");          // UTF-8 -> WinAnsi -> wapas UTF-8
    doc.line(72, 700, 520, 700);
    doc.rect(72, 600, 100, 40, true);

    const double lastY = doc.wrappedText(72, 560, 120, "alpha beta gamma delta epsilon zeta eta theta iota kappa");
    NOVA_CHECK_LT(lastY, 560.0);

    NOVA_CHECK_EQ(doc.addPage(), 1);
    doc.setFont(Pdf::Font::Courier, 10);
    doc.setTextColor(Pdf::Color{0.5, 0.0, 0.0});
    doc.text(50, 800, "Second page text");
    NOVA_CHECK_EQ(doc.pageCount(), 2);
    NOVA_CHECK_THROWS(doc.selectPage(5));

    const std::string pdf = doc.bytes();
    NOVA_CHECK_TRUE(startsWith(pdf, "%PDF-1.4"));
    NOVA_CHECK_TRUE(endsWith(pdf, "%%EOF\n"));
    NOVA_CHECK_TRUE(contains(pdf, "/Type /Catalog"));
    NOVA_CHECK_TRUE(contains(pdf, "/BaseFont /Helvetica"));
    NOVA_CHECK_TRUE(contains(pdf, "/BaseFont /Courier"));
    NOVA_CHECK_TRUE(contains(pdf, "startxref"));
}

// ============================================================
//  6. Pdf — reader (apne writer ka text wapas)
// ============================================================
{
    Pdf doc;
    doc.addPage();
    doc.setFont(Pdf::Font::TimesRoman, 14);
    doc.text(72, 760, "Hello Nova");
    doc.text(72, 740, "a (b) c \\ d");
    doc.text(72, 720, "caf\xC3\xA9");
    doc.wrappedText(72, 660, 120, "alpha beta gamma delta epsilon zeta eta theta iota kappa");
    doc.addPage();
    doc.text(50, 800, "Second page text");

    const std::string pdf = doc.bytes();

    NOVA_CHECK_EQ(Pdf::countPages(pdf), 2);

    const std::vector<std::string> pages = Pdf::extractPages(pdf);
    NOVA_CHECK_EQ(pages.size(), 2u);

    const std::string text = Pdf::extractText(pdf);
    NOVA_CHECK_TRUE(contains(text, "Hello Nova"));
    NOVA_CHECK_TRUE(contains(text, "a (b) c \\ d"));
    NOVA_CHECK_TRUE(contains(text, "caf\xC3\xA9"));
    NOVA_CHECK_TRUE(contains(text, "alpha"));
    NOVA_CHECK_TRUE(contains(text, "kappa"));
    NOVA_CHECK_TRUE(contains(text, "Second page text"));

    // wrapped text ki alag-alag lines aani chahiye
    NOVA_CHECK_TRUE(contains(text, "\n"));

    // galat input
    NOVA_CHECK_THROWS(Pdf::extractText(std::string("ye pdf nahi hai")));

    // file par save -> file se text
    TempFile temp("nova-media-pdf-");
    NOVA_CHECK_TRUE(doc.save(temp.path()));
    NOVA_CHECK_TRUE(contains(Pdf::extractTextFile(temp.path()), "Hello Nova"));
}

// ============================================================
//  7. Xlsx — write
// ============================================================
{
    Xlsx::Workbook book;
    Xlsx::Sheet& sales = book.addSheet("Sales");
    sales.setCell(0, 0, Xlsx::Cell::fromString("Ram"));
    sales.setCell(0, 1, Xlsx::Cell::fromNumber(1200));
    sales.setCell(0, 2, Xlsx::Cell::fromBool(true));
    sales.setCell(1, 0, Xlsx::Cell::fromString("Sita"));
    sales.setCell(1, 1, Xlsx::Cell::fromNumber(950.5));
    sales.setCell(1, 2, Xlsx::Cell::fromFormula("SUM(B1:B2)", 2150.5));
    sales.setCell(2, 0, Xlsx::Cell::fromString("Ram"));   // wahi string dobara (shared string reuse)

    Xlsx::Sheet& notes = book.addSheet("Notes");
    notes.setCell(0, 0, Xlsx::Cell::fromString("hello, world"));
    notes.setCell(1, 1, Xlsx::Cell::fromNumber(-3.25));

    NOVA_CHECK_EQ(book.sheetCount(), 2);
    NOVA_CHECK_EQ(book.sheetIndex("Notes"), 1);
    NOVA_CHECK_EQ(book.sheetIndex("nope"), -1);
    NOVA_CHECK_THROWS(book.addSheet("Sales"));     // duplicate naam
    NOVA_CHECK_THROWS(book.sheet("nope"));

    const std::string bytes = book.bytes();
    const std::vector<std::string> names = Zip::names(bytes);

    bool hasWorkbook = false;
    bool hasSheet1 = false;
    bool hasShared = false;
    bool hasStyles = false;
    bool hasTypes = false;
    bool hasRels = false;
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (names[i] == "xl/workbook.xml") hasWorkbook = true;
        if (names[i] == "xl/worksheets/sheet1.xml") hasSheet1 = true;
        if (names[i] == "xl/sharedStrings.xml") hasShared = true;
        if (names[i] == "xl/styles.xml") hasStyles = true;
        if (names[i] == "[Content_Types].xml") hasTypes = true;
        if (names[i] == "xl/_rels/workbook.xml.rels") hasRels = true;
    }
    NOVA_CHECK_TRUE(hasWorkbook);
    NOVA_CHECK_TRUE(hasSheet1);
    NOVA_CHECK_TRUE(hasShared);
    NOVA_CHECK_TRUE(hasStyles);
    NOVA_CHECK_TRUE(hasTypes);
    NOVA_CHECK_TRUE(hasRels);
}

// ============================================================
//  8. Xlsx — load round trip (string / number / bool / formula)
// ============================================================
{
    Xlsx::Workbook book;
    Xlsx::Sheet& sales = book.addSheet("Sales");
    sales.setCell(0, 0, Xlsx::Cell::fromString("Ram"));
    sales.setCell(0, 1, Xlsx::Cell::fromNumber(1200));
    sales.setCell(0, 2, Xlsx::Cell::fromBool(true));
    sales.setCell(1, 0, Xlsx::Cell::fromString("Sita"));
    sales.setCell(1, 1, Xlsx::Cell::fromNumber(950.5));
    sales.setCell(1, 2, Xlsx::Cell::fromFormula("SUM(B1:B2)", 2150.5));
    sales.setCell(2, 0, Xlsx::Cell::fromString("Ram"));

    Xlsx::Sheet& notes = book.addSheet("Notes");
    notes.setCell(0, 0, Xlsx::Cell::fromString("hello, world"));
    notes.setCell(1, 1, Xlsx::Cell::fromNumber(-3.25));

    const Xlsx::Workbook back = Xlsx::Workbook::load(book.bytes());
    NOVA_CHECK_EQ(back.sheetCount(), 2);
    NOVA_CHECK_STR_EQ(back.sheets()[0].name, "Sales");
    NOVA_CHECK_STR_EQ(back.sheets()[1].name, "Notes");

    const Xlsx::Sheet& backSales = back.sheet("Sales");
    NOVA_CHECK_EQ(backSales.rowCount(), 3);
    NOVA_CHECK_STR_EQ(backSales.getCell(0, 0).toString(), "Ram");
    NOVA_CHECK_STR_EQ(backSales.getCell(0, 0).type == Xlsx::Cell::Type::String ? "str" : "other", "str");
    NOVA_CHECK_NEAR(backSales.getCell(0, 1).toNumber(), 1200.0, 1e-9);
    NOVA_CHECK_TRUE(backSales.getCell(0, 2).isBool());
    NOVA_CHECK_TRUE(backSales.getCell(0, 2).boolean);
    NOVA_CHECK_STR_EQ(backSales.getCell(1, 0).toString(), "Sita");
    NOVA_CHECK_NEAR(backSales.getCell(1, 1).toNumber(), 950.5, 1e-9);
    NOVA_CHECK_TRUE(backSales.getCell(1, 2).isFormula());
    NOVA_CHECK_STR_EQ(backSales.getCell(1, 2).value, "SUM(B1:B2)");
    NOVA_CHECK_NEAR(backSales.getCell(1, 2).toNumber(), 2150.5, 1e-9);
    NOVA_CHECK_STR_EQ(backSales.getCell(2, 0).toString(), "Ram");

    // khaali cell
    NOVA_CHECK_TRUE(backSales.getCell(9, 9).isEmpty());
    NOVA_CHECK_STR_EQ(backSales.getCell(9, 9).toString(), "");

    const Xlsx::Sheet& backNotes = back.sheet("Notes");
    NOVA_CHECK_STR_EQ(backNotes.getCell(0, 0).toString(), "hello, world");
    NOVA_CHECK_NEAR(backNotes.getCell(1, 1).toNumber(), -3.25, 1e-9);

    // file par save -> loadFile
    TempFile temp("nova-media-xlsx-");
    NOVA_CHECK_TRUE(book.save(temp.path()));
    const Xlsx::Workbook fromFile = Xlsx::Workbook::loadFile(temp.path());
    NOVA_CHECK_STR_EQ(fromFile.sheet("Sales").getCell(0, 0).toString(), "Ram");

    // galat input
    NOVA_CHECK_THROWS(Xlsx::Workbook::load(std::string("ye zip nahi hai")));
}

// ============================================================
//  9. Xlsx — bahar ki (foreign) file padhna: inlineStr + missing r
// ============================================================
{
    const std::string workbookXml =
        "<?xml version=\"1.0\"?><workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" "
        "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\">"
        "<sheets><sheet name=\"S1\" sheetId=\"1\" r:id=\"rId1\"/></sheets></workbook>";
    const std::string relsXml =
        "<?xml version=\"1.0\"?><Relationships "
        "xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
        "<Relationship Id=\"rId1\" "
        "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" "
        "Target=\"worksheets/sheet1.xml\"/></Relationships>";
    const std::string sheetXml =
        "<?xml version=\"1.0\"?><worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\">"
        "<sheetData><row r=\"1\"><c r=\"A1\" t=\"inlineStr\"><is><t>inline hi</t></is></c>"
        "<c r=\"B1\"><v>7</v></c></row>"
        "<row r=\"2\"><c r=\"C2\" t=\"b\"><v>0</v></c></row></sheetData></worksheet>";

    const std::vector<Zip::Entry> entries = {
        Zip::Entry{"xl/workbook.xml", workbookXml},
        Zip::Entry{"xl/_rels/workbook.xml.rels", relsXml},
        Zip::Entry{"xl/worksheets/sheet1.xml", sheetXml}};
    const std::string zipBytes = Zip::writeBytes(entries);

    const Xlsx::Workbook foreign = Xlsx::Workbook::load(zipBytes);
    NOVA_CHECK_EQ(foreign.sheetCount(), 1);
    NOVA_CHECK_STR_EQ(foreign.sheets()[0].name, "S1");
    NOVA_CHECK_STR_EQ(foreign.sheet("S1").getCell(0, 0).toString(), "inline hi");
    NOVA_CHECK_NEAR(foreign.sheet("S1").getCell(0, 1).toNumber(), 7.0, 1e-9);
    NOVA_CHECK_TRUE(foreign.sheet("S1").getCell(1, 2).isBool());
    NOVA_CHECK_FALSE(foreign.sheet("S1").getCell(1, 2).boolean);
}

// ============================================================
//  10. Xlsx — CSV helpers + column names
// ============================================================
{
    const Xlsx::Sheet csvSheet = Xlsx::Sheet::fromCsv("name,age\nRam,20\nSita,21\n", "People");
    NOVA_CHECK_STR_EQ(csvSheet.name, "People");
    NOVA_CHECK_EQ(csvSheet.rowCount(), 3);
    NOVA_CHECK_EQ(csvSheet.columnCount(), 2);
    NOVA_CHECK_STR_EQ(csvSheet.getCell(1, 0).toString(), "Ram");
    NOVA_CHECK_STR_EQ(csvSheet.getCell(2, 1).toString(), "21");
    NOVA_CHECK_STR_EQ(csvSheet.toCsv(), "name,age\nRam,20\nSita,21\n");

    // beech me khaali cell wali CSV
    const Xlsx::Sheet holes = Xlsx::Sheet::fromCsv("a,,c\n");
    NOVA_CHECK_EQ(holes.rowCount(), 1);
    NOVA_CHECK_EQ(holes.columnCount(), 3);
    NOVA_CHECK_STR_EQ(holes.getCell(0, 1).toString(), "");

    NOVA_CHECK_STR_EQ(Xlsx::Sheet::columnName(0), "A");
    NOVA_CHECK_STR_EQ(Xlsx::Sheet::columnName(25), "Z");
    NOVA_CHECK_STR_EQ(Xlsx::Sheet::columnName(26), "AA");
    NOVA_CHECK_STR_EQ(Xlsx::Sheet::columnName(701), "ZZ");
    NOVA_CHECK_STR_EQ(Xlsx::Sheet::columnName(702), "AAA");
    NOVA_CHECK_EQ(Xlsx::Sheet::columnIndex("A"), 0);
    NOVA_CHECK_EQ(Xlsx::Sheet::columnIndex("AA"), 26);
    NOVA_CHECK_EQ(Xlsx::Sheet::columnIndex("zz"), 701);
    NOVA_CHECK_EQ(Xlsx::Sheet::columnIndex("A1"), -1);
    NOVA_CHECK_EQ(Xlsx::Sheet::columnIndex(""), -1);

    // workbook-level helpers
    Xlsx::Workbook book;
    book.addSheet("One");
    book.setCell("One", 0, 0, Xlsx::Cell::fromString("x"));
    book.setCell("One", 1, 1, Xlsx::Cell::fromNumber(4.5));
    NOVA_CHECK_STR_EQ(book.getCell("One", 0, 0).toString(), "x");
    NOVA_CHECK_NEAR(book.getCell("One", 1, 1).toNumber(), 4.5, 1e-9);
    NOVA_CHECK_THROWS(book.setCell("Nope", 0, 0, Xlsx::Cell::fromString("x")));
    NOVA_CHECK_THROWS(book.setCell("One", -1, 0, Xlsx::Cell::fromString("x")));
    NOVA_CHECK_THROWS(book.sheetAt(9));
}

NOVA_TEST_END();
