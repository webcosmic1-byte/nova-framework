// ============================================================
//  examples/media_kit.cpp — nova::Image + nova::Pdf + nova::Xlsx
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_media_kit
//      ./build/example_media_kit
//
//  Ye program current folder me kuch files banata hai:
//      media_kit_banner.png / .bmp / .ppm / .jpg
//      media_kit_thumb.png
//      media_kit_report.pdf
//      media_kit_sales.xlsx
//  aur phir unhi ko wapas padh kar summary print karta hai.
// ============================================================

#include <nova/Image.hpp>
#include <nova/Pdf.hpp>
#include <nova/Xlsx.hpp>

#include <cstdio>
#include <string>
#include <vector>

using namespace nova;

namespace {

// ek chhota banner: gradient background + laal patti
Image makeBanner(int width, int height)
{
    Image img(width, height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            Image::Color c;
            c.r = static_cast<std::uint8_t>(40 + (x * 180) / width);
            c.g = static_cast<std::uint8_t>(60 + (y * 120) / height);
            c.b = static_cast<std::uint8_t>(160);
            c.a = 255;
            img.setPixel(x, y, c);
        }
    }

    Image stripe(width, height / 6, Image::Color{220, 40, 40, 255});
    img.paste(stripe, 0, height / 3);
    return img;
}

} // namespace

int main()
{
    // ---------- 1. Image ----------
    Image banner = makeBanner(240, 120);
    banner = banner.blur(1).grayscale();   // halka blur, phir grey

    banner.savePng("media_kit_banner.png");
    banner.saveBmp("media_kit_banner.bmp");
    banner.savePpm("media_kit_banner.ppm");
    banner.saveJpeg("media_kit_banner.jpg", 85);

    const Image thumb = banner.thumbnail(64, 64);
    thumb.savePng("media_kit_thumb.png");

    const Image loaded = Image::loadFile("media_kit_banner.png");
    std::printf("image  : %dx%d, %d channel, %zu bytes PNG\n", loaded.width, loaded.height, loaded.channels,
                loaded.toPng().size());
    std::printf("thumb  : %dx%d (aspect barqarar)\n", thumb.width, thumb.height);
    std::printf("base64 : %zu chars (data URL ke liye)\n", banner.toBase64Png().size());

    // ---------- 2. PDF ----------
    Pdf doc;
    doc.addPage();
    doc.setFont(Pdf::Font::HelveticaBold, 22);
    doc.setTextColor(Pdf::Color{0.1, 0.2, 0.5});
    doc.text(72, 760, "Nova Media Kit");
    doc.setFont(Pdf::Font::Helvetica, 10);
    doc.setTextColor(Pdf::Color{0.0, 0.0, 0.0});
    doc.text(72, 740, "Image + Pdf + Xlsx — ek hi chunk me");
    doc.line(72, 730, 523, 730);

    doc.setFont(Pdf::Font::TimesRoman, 11);
    doc.wrappedText(72, 705, 450,
                    "Ye PDF nova::Pdf writer se bani hai: Helvetica/Times/Courier built-in fonts, "
                    "text at (x, y), lines, rectangles aur multi-page support. Neeche ek chhoti table "
                    "bhi hai jo text se hi bani hai.");

    // chhoti table
    const std::vector<std::string> rows = {"Ram|1200", "Sita|950", "Total|2150"};
    double y = 640;
    doc.setFont(Pdf::Font::Courier, 10);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const std::size_t bar = rows[i].find('|');
        doc.text(80, y, rows[i].substr(0, bar));
        doc.text(300, y, rows[i].substr(bar + 1));
        y -= 16;
    }
    doc.rect(72, y + 6, 300, 60, false);

    doc.addPage();
    doc.setFont(Pdf::Font::Helvetica, 12);
    doc.text(72, 760, "Page 2 — sirf ye line");
    doc.save("media_kit_report.pdf");

    const std::string pdfText = Pdf::extractTextFile("media_kit_report.pdf");
    std::printf("pdf    : %d pages, reader ne %zu chars text nikala\n", Pdf::countPages(doc.bytes()), pdfText.size());
    std::printf("pdf    : pehli line = %s\n", pdfText.substr(0, pdfText.find('\n')).c_str());

    // ---------- 3. Xlsx ----------
    Xlsx::Workbook book;
    Xlsx::Sheet& sales = book.addSheet("Sales");
    sales.appendRow(std::vector<std::string>{"Naam", "Amount", "Paid"});
    sales.setCell(1, 0, Xlsx::Cell::fromString("Ram"));
    sales.setCell(1, 1, Xlsx::Cell::fromNumber(1200));
    sales.setCell(1, 2, Xlsx::Cell::fromBool(true));
    sales.setCell(2, 0, Xlsx::Cell::fromString("Sita"));
    sales.setCell(2, 1, Xlsx::Cell::fromNumber(950));
    sales.setCell(2, 2, Xlsx::Cell::fromBool(false));
    sales.setCell(3, 0, Xlsx::Cell::fromString("Total"));
    sales.setCell(3, 1, Xlsx::Cell::fromFormula("SUM(B2:B3)", 2150));

    // CSV se ek doosra sheet
    book.sheets().push_back(Xlsx::Sheet::fromCsv("city,count\nPune,3\nDelhi,5\n", "Cities"));
    book.save("media_kit_sales.xlsx");

    const Xlsx::Workbook back = Xlsx::Workbook::loadFile("media_kit_sales.xlsx");
    std::printf("xlsx   : %d sheets (%s, %s)\n", back.sheetCount(), back.sheets()[0].name.c_str(),
                back.sheets()[1].name.c_str());
    std::printf("xlsx   : Sales!A1=%s  B4=%s (formula %s)\n", back.sheet("Sales").getCell(0, 0).toString().c_str(),
                back.sheet("Sales").getCell(3, 1).toString().c_str(),
                back.sheet("Sales").getCell(3, 1).value.c_str());
    std::printf("xlsx   : Cities CSV =\n%s", back.sheet("Cities").toCsv().c_str());

    std::printf("\ndone — files current folder me likhi gayi hain\n");
    return 0;
}
