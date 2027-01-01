#pragma once

#include <string>
#include <string_view>
#include <vector>

#include <nova/Pdf/PdfError.hpp>

namespace nova {

// ============================================================
//  nova::Pdf — chhota PDF writer + bahut basic text reader
//
//  Writer: pages, built-in fonts (Helvetica / Times / Courier — WinAnsi),
//  text at (x, y), font size + colour, line / rectangle, multi-page,
//  text wrapping helper, bytes() / save(path).
//
//  Reader: apne hi writer se bane PDF ka plain text nikalta hai
//  (objects + streams parse karke Tj / TJ / ' / " operators).
//  Uncompressed aur FlateDecode dono streams chalte hain.
//
//  Usage:
//      nova::Pdf doc;                                  // A4
//      doc.addPage();
//      doc.setFont(nova::Pdf::Font::Helvetica, 18);
//      doc.setTextColor({0, 0, 0});
//      doc.text(72, 760, "Hello Nova");
//      doc.line(72, 740, 520, 740);
//      doc.save("out.pdf");
//
//      std::string text = nova::Pdf::extractText(pdfBytes);
//
//  Coordinates: PDF ki tarah origin neeche-LEFT par, y upar ki taraf badhta
//  hai. Units = points (1/72 inch). A4 = 595 x 842.
// ============================================================
class Pdf {
public:
    enum class Font {
        Helvetica,
        HelveticaBold,
        HelveticaOblique,
        HelveticaBoldOblique,
        TimesRoman,
        TimesBold,
        TimesItalic,
        TimesBoldItalic,
        Courier,
        CourierBold
    };

    struct Color {
        double r = 0.0;   // 0.0 - 1.0
        double g = 0.0;
        double b = 0.0;
    };

    // A4 (595 x 842 pt)
    Pdf();
    Pdf(double pageWidth, double pageHeight);

    static Pdf a4();
    static Pdf letter();   // 612 x 792 pt

    // ---- pages ----
    int addPage();                 // naya page jodo, index return karta hai
    int pageCount() const { return static_cast<int>(pages_.size()); }
    void selectPage(int index);    // aage ka drawing is page par
    int currentPage() const { return current_; }

    // ---- style ----
    void setFont(Font font, double size = 12.0);
    void setTextColor(Color color);
    void setDrawColor(Color color);
    void setFillColor(Color color);
    void setLineWidth(double width);

    // ---- drawing ----
    void text(double x, double y, const std::string& text);
    // text ko maxWidth me todta hai; har line ka y return karta hai (aakhir wali)
    double wrappedText(double x, double y, double maxWidth, const std::string& body, double lineHeight = 1.25);

    void line(double x1, double y1, double x2, double y2);
    void rect(double x, double y, double width, double height, bool fill = false);

    // aadha-adhura path (moveTo/lineTo/strokePath)
    void moveTo(double x, double y);
    void lineTo(double x, double y);
    void strokePath();

    // ---- output ----
    std::string bytes() const;
    bool save(const std::string& path) const;

    // ---- reader (basic) ----
    // Saare pages ka text, '\n' se juda hua.
    static std::string extractText(std::string_view pdfBytes);
    static std::string extractTextFile(const std::string& path);
    // Ek-ek content stream ka text (page order me, jaisa file me hai).
    static std::vector<std::string> extractPages(std::string_view pdfBytes);
    // "/Type /Page" objects ki ginti (approx).
    static int countPages(std::string_view pdfBytes);

private:
    struct Page {
        double width = 595.0;
        double height = 842.0;
        std::string content;   // content stream ka text
    };

    std::vector<Page> pages_;
    int current_ = -1;
    double pageWidth_ = 595.0;
    double pageHeight_ = 842.0;
    Font font_ = Font::Helvetica;
    double fontSize_ = 12.0;
    Color textColor_{0.0, 0.0, 0.0};
    Color drawColor_{0.0, 0.0, 0.0};
    Color fillColor_{0.0, 0.0, 0.0};
    double lineWidth_ = 1.0;

    void appendOp(const std::string& op);
};

} // namespace nova
