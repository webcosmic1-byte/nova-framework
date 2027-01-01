// ============================================================
//  nova::Pdf — PDF writer (PDF 1.4, uncompressed content streams)
// ============================================================

#include <nova/Pdf/Pdf.hpp>

#include <nova/File/FileSystem.hpp>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace nova {

namespace {

const char* const kFontNames[10] = {
    "Helvetica",
    "Helvetica-Bold",
    "Helvetica-Oblique",
    "Helvetica-BoldOblique",
    "Times-Roman",
    "Times-Bold",
    "Times-Italic",
    "Times-BoldItalic",
    "Courier",
    "Courier-Bold"};

int fontIndex(Pdf::Font font)
{
    const int value = static_cast<int>(font);
    if (value < 0 || value >= 10) return 0;
    return value;
}

// number -> PDF ke liye saaf text ("12", "12.5", "0.333")
std::string num(double value)
{
    char buffer[64];
    std::snprintf(buffer, sizeof buffer, "%.3f", value);
    std::string text(buffer);
    while (!text.empty() && text[text.size() - 1] == '0') text.erase(text.size() - 1);
    if (!text.empty() && text[text.size() - 1] == '.') text.erase(text.size() - 1);
    if (text == "-0" || text.empty()) text = "0";
    return text;
}

// UTF-8 -> WinAnsi (ASCII + Latin-1). Baaki characters '?' ban jaate hain.
std::string toWinAnsi(const std::string& utf8)
{
    std::string out;
    std::size_t i = 0;
    while (i < utf8.size()) {
        const unsigned char c = static_cast<unsigned char>(utf8[i]);
        if (c < 0x80) {
            out += static_cast<char>(c);
            ++i;
            continue;
        }
        // 2-byte sequence
        if ((c & 0xE0) == 0xC0 && i + 1 < utf8.size()) {
            const unsigned int cp = ((c & 0x1Fu) << 6) |
                                    (static_cast<unsigned char>(utf8[i + 1]) & 0x3Fu);
            if (cp >= 0xA0 && cp <= 0xFF) {
                out += static_cast<char>(cp);
            } else {
                out += '?';
            }
            i += 2;
            continue;
        }
        // 3-byte sequence
        if ((c & 0xF0) == 0xE0 && i + 2 < utf8.size()) {
            out += '?';
            i += 3;
            continue;
        }
        out += '?';
        ++i;
    }
    return out;
}

// PDF string ke liye escape
std::string escapeText(const std::string& text)
{
    std::string out;
    out.reserve(text.size() + 8);
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == '(' || c == ')' || c == '\\') {
            out += '\\';
            out += static_cast<char>(c);
        } else if (c < 0x20) {
            out += ' ';
        } else {
            out += static_cast<char>(c);
        }
    }
    return out;
}

// ek character ki approx width (em ke fraction me) — wrapping ke liye kaafi
double approxCharWidth(Pdf::Font font, char c)
{
    const int index = fontIndex(font);
    if (index >= 8) return 0.6;   // Courier (monospace)
    if (c == ' ') return 0.28;
    if (c == 'i' || c == 'l' || c == 'I' || c == 'j' || c == '.' || c == ',' || c == '\'' || c == '!' ||
        c == '|') {
        return 0.28;
    }
    if (c == 'm' || c == 'w' || c == 'M' || c == 'W') return 0.83;
    if (c >= 'A' && c <= 'Z') return 0.67;
    if (c >= '0' && c <= '9') return 0.56;
    return 0.5;
}

double textWidth(Pdf::Font font, double size, const std::string& text)
{
    double total = 0.0;
    for (std::size_t i = 0; i < text.size(); ++i) total += approxCharWidth(font, text[i]);
    return total * size;
}

} // namespace

// ------------------------------------------------------------
//  construction
// ------------------------------------------------------------

Pdf::Pdf() = default;

Pdf::Pdf(double pageWidth, double pageHeight)
{
    if (pageWidth <= 0.0 || pageHeight <= 0.0) throw PdfError("Pdf: page size galat hai");
    pageWidth_ = pageWidth;
    pageHeight_ = pageHeight;
}

Pdf Pdf::a4() { return Pdf(595.0, 842.0); }

Pdf Pdf::letter() { return Pdf(612.0, 792.0); }

// ------------------------------------------------------------
//  pages
// ------------------------------------------------------------

int Pdf::addPage()
{
    Page page;
    page.width = pageWidth_;
    page.height = pageHeight_;
    pages_.push_back(page);
    current_ = static_cast<int>(pages_.size()) - 1;
    return current_;
}

void Pdf::selectPage(int index)
{
    if (index < 0 || index >= static_cast<int>(pages_.size())) {
        throw PdfError("Pdf::selectPage: aisa page nahi hai: " + std::to_string(index));
    }
    current_ = index;
}

void Pdf::appendOp(const std::string& op)
{
    if (pages_.empty()) throw PdfError("Pdf: pehle addPage() karo");
    pages_[static_cast<std::size_t>(current_)].content += op;
}

// ------------------------------------------------------------
//  style
// ------------------------------------------------------------

void Pdf::setFont(Font font, double size)
{
    if (size <= 0.0) throw PdfError("Pdf::setFont: size 0 se bada hona chahiye");
    font_ = font;
    fontSize_ = size;
}

void Pdf::setTextColor(Color color) { textColor_ = color; }
void Pdf::setDrawColor(Color color) { drawColor_ = color; }
void Pdf::setFillColor(Color color) { fillColor_ = color; }

void Pdf::setLineWidth(double width)
{
    if (width <= 0.0) throw PdfError("Pdf::setLineWidth: width 0 se bada hona chahiye");
    lineWidth_ = width;
}

// ------------------------------------------------------------
//  drawing
// ------------------------------------------------------------

void Pdf::text(double x, double y, const std::string& text)
{
    const std::string encoded = escapeText(toWinAnsi(text));
    std::string op;
    op += "BT\n";
    op += "/F" + std::to_string(fontIndex(font_) + 1) + " " + num(fontSize_) + " Tf\n";
    op += num(textColor_.r) + " " + num(textColor_.g) + " " + num(textColor_.b) + " rg\n";
    op += "1 0 0 1 " + num(x) + " " + num(y) + " Tm\n";
    op += "(" + encoded + ") Tj\n";
    op += "ET\n";
    appendOp(op);
}

double Pdf::wrappedText(double x, double y, double maxWidth, const std::string& body, double lineHeight)
{
    if (maxWidth <= 0.0) throw PdfError("Pdf::wrappedText: maxWidth 0 se bada hona chahiye");

    // pehle hard newlines par todo, phir har tukde ko words me
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start <= body.size()) {
        std::size_t end = body.find('\n', start);
        const bool last = end == std::string::npos;
        const std::string paragraph = body.substr(start, last ? std::string::npos : end - start);

        std::string line;
        std::size_t pos = 0;
        while (pos < paragraph.size()) {
            // ek word (space ke saath)
            while (pos < paragraph.size() && paragraph[pos] == ' ') ++pos;
            const std::size_t wordStart = pos;
            while (pos < paragraph.size() && paragraph[pos] != ' ') ++pos;
            const std::string word = paragraph.substr(wordStart, pos - wordStart);
            if (word.empty()) continue;

            const std::string candidate = line.empty() ? word : (line + " " + word);
            if (!line.empty() && textWidth(font_, fontSize_, candidate) > maxWidth) {
                lines.push_back(line);
                line = word;
            } else {
                line = candidate;
            }
            // ek hi word maxWidth se bada ho to bhi ek line me hi rakhte hain
        }
        lines.push_back(line);

        if (last) break;
        start = end + 1;
    }

    const double step = fontSize_ * lineHeight;
    double cursor = y;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        text(x, cursor, lines[i]);
        cursor -= step;
    }
    return cursor + step;   // aakhri line ka y
}

void Pdf::line(double x1, double y1, double x2, double y2)
{
    std::string op;
    op += num(drawColor_.r) + " " + num(drawColor_.g) + " " + num(drawColor_.b) + " RG\n";
    op += num(lineWidth_) + " w\n";
    op += num(x1) + " " + num(y1) + " m\n";
    op += num(x2) + " " + num(y2) + " l\n";
    op += "S\n";
    appendOp(op);
}

void Pdf::rect(double x, double y, double width, double height, bool fill)
{
    std::string op;
    if (fill) {
        op += num(fillColor_.r) + " " + num(fillColor_.g) + " " + num(fillColor_.b) + " rg\n";
    } else {
        op += num(drawColor_.r) + " " + num(drawColor_.g) + " " + num(drawColor_.b) + " RG\n";
        op += num(lineWidth_) + " w\n";
    }
    op += num(x) + " " + num(y) + " " + num(width) + " " + num(height) + " re\n";
    op += fill ? "f\n" : "S\n";
    appendOp(op);
}

void Pdf::moveTo(double x, double y)
{
    appendOp(num(drawColor_.r) + " " + num(drawColor_.g) + " " + num(drawColor_.b) + " RG\n" + num(lineWidth_) +
             " w\n" + num(x) + " " + num(y) + " m\n");
}

void Pdf::lineTo(double x, double y) { appendOp(num(x) + " " + num(y) + " l\n"); }

void Pdf::strokePath() { appendOp("S\n"); }

// ------------------------------------------------------------
//  output
// ------------------------------------------------------------

std::string Pdf::bytes() const
{
    if (pages_.empty()) throw PdfError("Pdf::bytes: ek bhi page nahi hai (addPage() karo)");

    const int pageCount = static_cast<int>(pages_.size());
    const int fontStart = 3 + 2 * pageCount;          // pehle font object ka number
    const int fontCount = 10;
    const int objectCount = fontStart + fontCount - 1;   // aakhri object ka number (objects 1..objectCount)

    std::string out = "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n";
    std::vector<std::size_t> offsets(static_cast<std::size_t>(objectCount) + 1, 0);

    auto beginObject = [&out, &offsets](int number) {
        offsets[static_cast<std::size_t>(number)] = out.size();
        out += std::to_string(number) + " 0 obj\n";
    };
    auto endObject = [&out]() { out += "endobj\n"; };

    // ---- 1: catalog ----
    beginObject(1);
    out += "<< /Type /Catalog /Pages 2 0 R >>\n";
    endObject();

    // ---- 2: pages ----
    beginObject(2);
    out += "<< /Type /Pages /Kids [";
    for (int i = 0; i < pageCount; ++i) out += " " + std::to_string(3 + 2 * i) + " 0 R";
    out += " ] /Count " + std::to_string(pageCount) + " >>\n";
    endObject();

    // ---- pages + content streams ----
    for (int i = 0; i < pageCount; ++i) {
        const Page& page = pages_[static_cast<std::size_t>(i)];
        const int pageObj = 3 + 2 * i;
        const int contentObj = 4 + 2 * i;

        beginObject(pageObj);
        out += "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " + num(page.width) + " " + num(page.height) +
               "] /Resources << /Font <<";
        for (int f = 0; f < fontCount; ++f) {
            out += " /F" + std::to_string(f + 1) + " " + std::to_string(fontStart + f) + " 0 R";
        }
        out += " >> >> /Contents " + std::to_string(contentObj) + " 0 R >>\n";
        endObject();

        beginObject(contentObj);
        out += "<< /Length " + std::to_string(page.content.size()) + " >>\nstream\n";
        out += page.content;
        out += "endstream\n";
        endObject();
    }

    // ---- fonts ----
    for (int f = 0; f < fontCount; ++f) {
        beginObject(fontStart + f);
        out += "<< /Type /Font /Subtype /Type1 /BaseFont /" + std::string(kFontNames[f]) +
               " /Encoding /WinAnsiEncoding >>\n";
        endObject();
    }

    // ---- xref ----
    const std::size_t xrefOffset = out.size();
    out += "xref\n0 " + std::to_string(objectCount + 1) + "\n";
    out += "0000000000 65535 f \n";
    for (int number = 1; number <= objectCount; ++number) {
        char entry[32];
        std::snprintf(entry, sizeof entry, "%010lu 00000 n \n",
                      static_cast<unsigned long>(offsets[static_cast<std::size_t>(number)]));
        out += entry;
    }
    out += "trailer\n<< /Size " + std::to_string(objectCount + 1) + " /Root 1 0 R >>\n";
    out += "startxref\n" + std::to_string(xrefOffset) + "\n%%EOF\n";
    return out;
}

bool Pdf::save(const std::string& path) const
{
    const std::string data = bytes();
    FileSystem::writeBytes(path, data.data(), data.size());
    return true;
}

} // namespace nova
