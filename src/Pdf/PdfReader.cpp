// ============================================================
//  nova::Pdf — basic text reader
//
//  Kaam: PDF ke objects/streams nikaalna, stream ko decode karna
//  (uncompressed ya FlateDecode) aur content stream me se
//  Tj / TJ / ' / " operators ka text jodna.
//
//  Ye "basic" hai — dekho docs/pdf.md me limits.
// ============================================================

#include <nova/Pdf/Pdf.hpp>

#include "../Format/Deflate.hpp"

#include <nova/File/FileSystem.hpp>

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace nova {

namespace {

bool isWhite(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\0'; }

bool isDelimiter(char c)
{
    return c == '(' || c == ')' || c == '<' || c == '>' || c == '[' || c == ']' || c == '{' || c == '}' ||
           c == '/' || c == '%';
}

// WinAnsi byte -> UTF-8 (ASCII direct, 0xA0-0xFF Latin-1, baaki '?')
void appendWinAnsi(std::string& out, unsigned char c)
{
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c >= 0xA0) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        out += '?';
    }
}

// zlib stream ko inflate karo (2-byte header hata kar raw DEFLATE)
std::string inflateZlib(const std::string& data)
{
    if (data.size() < 6) throw PdfError("Pdf: FlateDecode stream bahut chhota hai");
    const unsigned char cmf = static_cast<unsigned char>(data[0]);
    const unsigned char flg = static_cast<unsigned char>(data[1]);
    if ((cmf & 0x0F) != 8) throw PdfError("Pdf: FlateDecode stream ka zlib header galat hai");
    std::size_t start = 2;
    if (flg & 0x20) start += 4;
    if (start >= data.size()) throw PdfError("Pdf: FlateDecode stream adhura hai");
    return format_detail::inflateRaw(data.substr(start));
}

// ------------------------------------------------------------
//  content stream se text nikalna
// ------------------------------------------------------------

class ContentTextExtractor {
public:
    std::string run(const std::string& content)
    {
        std::string out;
        std::size_t pos = 0;
        const std::size_t n = content.size();

        while (pos < n) {
            const char c = content[pos];

            if (isWhite(c)) {
                ++pos;
                continue;
            }
            if (c == '%') {   // comment
                while (pos < n && content[pos] != '\n') ++pos;
                continue;
            }
            if (c == '(') {
                pos = readLiteralString(content, pos, out);
                continue;
            }
            if (c == '<') {
                if (pos + 1 < n && content[pos + 1] == '<') {   // dictionary
                    pos += 2;
                    continue;
                }
                pos = readHexString(content, pos, out);
                continue;
            }
            if (c == '>') {
                pos += (pos + 1 < n && content[pos + 1] == '>') ? 2 : 1;
                continue;
            }
            if (c == '[' || c == ']' || c == '{' || c == '}') {
                ++pos;
                continue;
            }
            if (c == '/') {   // name
                ++pos;
                while (pos < n && !isWhite(content[pos]) && !isDelimiter(content[pos])) ++pos;
                continue;
            }

            // number ya operator
            const std::size_t start = pos;
            while (pos < n && !isWhite(content[pos]) && !isDelimiter(content[pos])) ++pos;
            const std::string token = content.substr(start, pos - start);
            if (token.empty()) {
                ++pos;
                continue;
            }
            handleOperator(token, out);
        }

        // trailing spaces hata do, har line trim
        return trimLines(out);
    }

private:
    static std::string trimLines(const std::string& text)
    {
        std::string out;
        std::size_t start = 0;
        while (start <= text.size()) {
            std::size_t end = text.find('\n', start);
            const bool last = end == std::string::npos;
            std::string line = text.substr(start, last ? std::string::npos : end - start);
            while (!line.empty() && (line[line.size() - 1] == ' ' || line[line.size() - 1] == '\t')) {
                line.erase(line.size() - 1);
            }
            if (!last) {
                out += line;
                out += '\n';
                start = end + 1;
            } else {
                out += line;
                break;
            }
        }
        // shuru/aakhir ke khaali lines hata do
        while (!out.empty() && out[0] == '\n') out.erase(0, 1);
        while (!out.empty() && out[out.size() - 1] == '\n') out.erase(out.size() - 1);
        return out;
    }

    void handleOperator(const std::string& token, std::string& out)
    {
        if (token == "Td" || token == "TD" || token == "T*" || token == "Tm" || token == "ET") {
            if (!out.empty() && out[out.size() - 1] != '\n') out += '\n';
            return;
        }
        if (token == "BT") {
            if (!out.empty() && out[out.size() - 1] != '\n') out += '\n';
            return;
        }
        // Tj / TJ / ' / " — strings pehle hi out me ja chuke hain, kuch karna nahi
        (void)token;
    }

    // (...) literal string
    std::size_t readLiteralString(const std::string& content, std::size_t pos, std::string& out)
    {
        const std::size_t n = content.size();
        ++pos;   // '(' chhodo
        int depth = 1;
        std::string raw;
        while (pos < n && depth > 0) {
            const char c = content[pos];
            if (c == '\\') {
                ++pos;
                if (pos >= n) break;
                const char e = content[pos];
                switch (e) {
                case 'n': raw += '\n'; break;
                case 'r': raw += '\r'; break;
                case 't': raw += '\t'; break;
                case 'b': raw += '\b'; break;
                case 'f': raw += '\f'; break;
                case '(': raw += '('; break;
                case ')': raw += ')'; break;
                case '\\': raw += '\\'; break;
                case '\r': break;   // line continuation
                case '\n': break;
                default:
                    if (e >= '0' && e <= '7') {
                        int value = 0;
                        int digits = 0;
                        while (digits < 3 && pos < n && content[pos] >= '0' && content[pos] <= '7') {
                            value = value * 8 + (content[pos] - '0');
                            ++pos;
                            ++digits;
                        }
                        --pos;
                        raw += static_cast<char>(value & 0xFF);
                    } else {
                        raw += e;
                    }
                    break;
                }
                ++pos;
                continue;
            }
            if (c == '(') {
                ++depth;
                raw += c;
                ++pos;
                continue;
            }
            if (c == ')') {
                --depth;
                if (depth == 0) {
                    ++pos;
                    break;
                }
                raw += c;
                ++pos;
                continue;
            }
            raw += c;
            ++pos;
        }
        for (std::size_t i = 0; i < raw.size(); ++i) appendWinAnsi(out, static_cast<unsigned char>(raw[i]));
        return pos;
    }

    // <48656C6C6F> hex string
    std::size_t readHexString(const std::string& content, std::size_t pos, std::string& out)
    {
        const std::size_t n = content.size();
        ++pos;   // '<' chhodo
        std::string digits;
        while (pos < n && content[pos] != '>') {
            const char c = content[pos];
            if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) digits += c;
            ++pos;
        }
        if (pos < n) ++pos;   // '>' chhodo
        if (digits.size() % 2 != 0) digits += '0';
        for (std::size_t i = 0; i + 1 < digits.size(); i += 2) {
            int value = 0;
            for (int k = 0; k < 2; ++k) {
                const char c = digits[i + static_cast<std::size_t>(k)];
                int digit = 0;
                if (c >= '0' && c <= '9') {
                    digit = c - '0';
                } else if (c >= 'a' && c <= 'f') {
                    digit = c - 'a' + 10;
                } else {
                    digit = c - 'A' + 10;
                }
                value = value * 16 + digit;
            }
            appendWinAnsi(out, static_cast<unsigned char>(value));
        }
        return pos;
    }
};

// ------------------------------------------------------------
//  file ke andar ke streams nikaalna
// ------------------------------------------------------------

struct PdfStream {
    int objectNumber = 0;
    bool flateDecode = false;
    std::string data;
};

std::vector<PdfStream> collectStreams(std::string_view pdf)
{
    const std::string data(pdf);
    std::vector<PdfStream> streams;

    std::size_t pos = 0;
    while (true) {
        const std::size_t streamPos = data.find("stream", pos);
        if (streamPos == std::string::npos) break;

        // "endstream" me "stream" bhi hota hai — check karo ki ye shabd hai
        const bool isEndStream = streamPos >= 3 && data.compare(streamPos - 3, 3, "end") == 0;
        if (isEndStream) {
            pos = streamPos + 6;
            continue;
        }

        // is stream ka dictionary peechhe "<<" se shuru hota hai
        const std::size_t dictStart = data.rfind("<<", streamPos);
        PdfStream stream;
        if (dictStart != std::string::npos) {
            const std::string dict = data.substr(dictStart, streamPos - dictStart);
            stream.flateDecode = dict.find("/FlateDecode") != std::string::npos;
            // object number: dictionary se pehle "N 0 obj"
            const std::size_t objPos = data.rfind("obj", dictStart);
            if (objPos != std::string::npos) {
                std::size_t p = objPos;
                while (p > 0 && isWhite(data[p - 1])) --p;
                std::size_t numberEnd = p;
                while (p > 0 && data[p - 1] >= '0' && data[p - 1] <= '9') --p;
                if (numberEnd > p) stream.objectNumber = std::atoi(data.substr(p, numberEnd - p).c_str());
            }
        }

        std::size_t bodyStart = streamPos + 6;
        if (bodyStart < data.size() && data[bodyStart] == '\r') ++bodyStart;
        if (bodyStart < data.size() && data[bodyStart] == '\n') ++bodyStart;

        const std::size_t bodyEnd = data.find("endstream", bodyStart);
        if (bodyEnd == std::string::npos) break;
        stream.data = data.substr(bodyStart, bodyEnd - bodyStart);
        streams.push_back(stream);
        pos = bodyEnd + 9;
    }
    return streams;
}

} // namespace

// ------------------------------------------------------------
//  public reader API
// ------------------------------------------------------------

std::vector<std::string> Pdf::extractPages(std::string_view pdfBytes)
{
    if (pdfBytes.size() < 8 || pdfBytes.compare(0, 5, "%PDF-") != 0) {
        throw PdfError("Pdf::extractPages: ye PDF file nahi lagti (%PDF- header nahi mila)");
    }

    std::vector<std::string> pages;
    const std::vector<PdfStream> streams = collectStreams(pdfBytes);
    for (std::size_t i = 0; i < streams.size(); ++i) {
        std::string content;
        try {
            content = streams[i].flateDecode ? inflateZlib(streams[i].data) : streams[i].data;
        } catch (const std::exception&) {
            continue;   // kharab stream chhod do
        }
        ContentTextExtractor extractor;
        const std::string text = extractor.run(content);
        if (!text.empty()) pages.push_back(text);
    }
    return pages;
}

std::string Pdf::extractText(std::string_view pdfBytes)
{
    const std::vector<std::string> pages = extractPages(pdfBytes);
    std::string out;
    for (std::size_t i = 0; i < pages.size(); ++i) {
        if (i > 0) out += "\n";
        out += pages[i];
    }
    return out;
}

std::string Pdf::extractTextFile(const std::string& path)
{
    const std::vector<std::uint8_t> bytes = FileSystem::readBytes(path);
    return extractText(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

int Pdf::countPages(std::string_view pdfBytes)
{
    const std::string data(pdfBytes);
    int count = 0;
    std::size_t pos = 0;
    while (true) {
        pos = data.find("/Page", pos);
        if (pos == std::string::npos) break;
        const std::size_t after = pos + 5;
        // "/Pages" ko chhod do — sirf "/Page"
        const bool isPages = after < data.size() && data[after] == 's';
        if (!isPages) ++count;
        pos = after;
    }
    return count;
}

} // namespace nova
