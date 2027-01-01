// ============================================================
//  nova::Mail::Message — RFC 5322 / MIME message builder
//  (headers + CRLF + folding, quoted-printable / base64, multipart)
// ============================================================

#include <nova/Mail/Message.hpp>

#include <nova/Encoding/Base64.hpp>
#include <nova/Uuid.hpp>

#include <cstdio>
#include <ctime>
#include <sstream>

namespace nova {
namespace Mail {

namespace {

const char* const kCrlf = "\r\n";

std::string joinList(const std::vector<std::string>& items, const char* sep)
{
    std::string out;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i) out += sep;
        out += items[i];
    }
    return out;
}

// "file.pdf" -> "file.pdf" (quotes / CRLF hata do — header injection se bachne ke liye)
std::string quoteParam(const std::string& value)
{
    std::string clean = sanitizeHeaderValue(value);
    std::string out;
    for (char c : clean) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return "\"" + out + "\"";
}

std::string trimSpaces(const std::string& text)
{
    const std::size_t first = text.find_first_not_of(" \t");
    if (first == std::string::npos) return std::string();
    const std::size_t last = text.find_last_not_of(" \t");
    return text.substr(first, last - first + 1);
}

// Address check: SMTP command injection (CRLF) aur "<>" tod-fod dono rokta hai.
// "user@example.com" aur "Alice <alice@example.com>" — dono form valid hain,
// kyunki angle brackets ke andar wala hissa hi asli address hota hai.
bool validAddress(const std::string& address)
{
    if (address.empty()) return false;
    for (char c : address) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7f) return false;      // CR / LF / control chars
    }

    std::string addr = address;
    const std::size_t lt = address.find('<');
    if (lt != std::string::npos) {
        const std::size_t gt = address.find('>', lt + 1);
        if (gt == std::string::npos) return false;
        if (address.find('<', lt + 1) != std::string::npos) return false;
        if (address.find('>', gt + 1) != std::string::npos) return false;
        addr = trimSpaces(address.substr(lt + 1, gt - lt - 1));
    } else if (address.find('>') != std::string::npos) {
        return false;
    }

    if (addr.empty()) return false;
    if (addr.find(' ') != std::string::npos || addr.find('\t') != std::string::npos) return false;
    const std::size_t at = addr.find('@');
    if (at == std::string::npos || at == 0 || at + 1 >= addr.size()) return false;
    if (addr.find('@', at + 1) != std::string::npos) return false;   // sirf ek '@'
    return true;
}

// header field-name: printable US-ASCII, ':' / space / control chars nahi
// (warna addHeader("X-Tag\r\nBcc: attacker@evil.com", "v") asli Bcc: header bana deta tha)
bool validHeaderName(const std::string& name)
{
    if (name.empty()) return false;
    for (char c : name) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u <= 0x20 || u >= 0x7f || c == ':') return false;
    }
    return true;
}

std::string randomBoundary(const char* suffix)
{
    // chhota boundary (23 char) — Content-Type header fold na ho
    const std::string id = Uuid::v4().toString();
    std::string out = "=_nova_";
    for (char c : id) {
        if (c == '-') continue;
        out += c;
        if (out.size() >= 23) break;
    }
    out += suffix;
    return out;
}

} // namespace

// ---- MIME helpers ----

std::string sanitizeHeaderValue(const std::string& value)
{
    std::string out;
    out.reserve(value.size());
    for (char c : value) {
        if (c == '\r' || c == '\n') {
            if (!out.empty() && out.back() != ' ') out += ' ';
        } else {
            out += c;
        }
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

std::string encodeQuotedPrintable(const std::string& text)
{
    std::string out;
    out.reserve(text.size() + text.size() / 4 + 16);
    std::size_t lineLength = 0;

    auto softBreak = [&out, &lineLength]() {
        out += "=\r\n";
        lineLength = 0;
    };
    auto putEncoded = [&](unsigned char c) {
        if (lineLength + 3 > 75) softBreak();
        char buf[4];
        std::snprintf(buf, sizeof buf, "=%02X", static_cast<unsigned int>(c));
        out += buf;
        lineLength += 3;
    };
    auto putPlain = [&](char c) {
        if (lineLength + 1 > 75) softBreak();
        out += c;
        ++lineLength;
    };

    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == '\r') {
            if (i + 1 < text.size() && text[i + 1] == '\n') ++i;
            out += "\r\n";
            lineLength = 0;
            continue;
        }
        if (c == '\n') {
            out += "\r\n";
            lineLength = 0;
            continue;
        }
        if (c == ' ' || c == '\t') {
            // line ke end me space/tab aa raha hai -> encode karo (warna mail client kaat deta hai)
            std::size_t j = i + 1;
            while (j < text.size() && (text[j] == ' ' || text[j] == '\t')) ++j;
            const bool atLineEnd = (j >= text.size() || text[j] == '\r' || text[j] == '\n');
            if (atLineEnd) putEncoded(c); else putPlain(static_cast<char>(c));
            continue;
        }
        if (c == '=' || c > 126 || c < 32 || c == 127) {
            putEncoded(c);
            continue;
        }
        putPlain(static_cast<char>(c));
    }
    return out;
}

std::string encodeBase64(const std::string& bytes, std::size_t lineLength)
{
    const std::string raw = Base64::encode(bytes);
    if (lineLength == 0) return raw;
    std::string out;
    out.reserve(raw.size() + (raw.size() / lineLength) * 2 + 2);
    for (std::size_t i = 0; i < raw.size(); i += lineLength) {
        if (i) out += kCrlf;
        out += raw.substr(i, lineLength);
    }
    return out;
}

std::string foldHeader(const std::string& name, const std::string& value)
{
    const std::string clean = sanitizeHeaderValue(value);
    const std::string prefix = name + ": ";
    const std::size_t limit = 76;

    if (prefix.size() + clean.size() <= limit) {
        return prefix + clean + kCrlf;
    }

    // token (space) par todo, continuation line " " se shuru hoti hai
    std::string out = prefix;
    std::size_t lineLength = prefix.size();
    std::size_t i = 0;
    while (i < clean.size()) {
        std::size_t space = clean.find(' ', i);
        std::string token = clean.substr(i, space == std::string::npos ? std::string::npos : space - i);
        if (lineLength > prefix.size() && lineLength + 1 + token.size() > limit) {
            out += kCrlf;
            out += " ";
            lineLength = 1;
        } else if (lineLength > 1 && lineLength != prefix.size()) {
            out += ' ';
            ++lineLength;
        }
        out += token;
        lineLength += token.size();
        if (space == std::string::npos) break;
        i = space + 1;
    }
    out += kCrlf;
    return out;
}

bool needsEncodedWord(const std::string& text)
{
    for (char c : text) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u > 126 || u < 32) return true;
    }
    return false;
}

std::string encodeWord(const std::string& text)
{
    if (!needsEncodedWord(text)) return text;
    std::string out;
    const std::size_t chunk = 45;     // 45 bytes -> 60 base64 chars + wrapper < 75
    std::size_t i = 0;
    while (i < text.size()) {
        // chunk ko UTF-8 character ke boundary par hi kaato — multi-byte
        // character ko beech se todne par decoder ko kachra milta tha.
        std::size_t end = i + chunk;
        if (end > text.size()) end = text.size();
        // agar end kisi continuation byte (10xxxxxx) par hai to peeche khisak jao
        while (end > i + 1 && end < text.size()
               && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
            --end;
        }
        if (i) out += "\r\n ";
        out += "=?UTF-8?B?";
        out += Base64::encode(text.substr(i, end - i));
        out += "?=";
        i = end;
    }
    return out;
}

std::string rfc5322Date(std::time_t when)
{
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &when);
#else
    gmtime_r(&when, &tm);
#endif
    static const char* const days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    static const char* const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                         "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const int wday = (tm.tm_wday >= 0 && tm.tm_wday < 7) ? tm.tm_wday : 0;
    const int mon = (tm.tm_mon >= 0 && tm.tm_mon < 12) ? tm.tm_mon : 0;
    char buf[64];
    std::snprintf(buf, sizeof buf, "%s, %02d %s %04d %02d:%02d:%02d +0000", days[wday],
                  tm.tm_mday, months[mon], tm.tm_year + 1900, tm.tm_hour, tm.tm_min, tm.tm_sec);
    return std::string(buf);
}

// ---- Message fluent setters ----

Message& Message::setFrom(const std::string& address)
{
    // galat address par MailError — CRLF wala address SMTP command inject kar sakta tha
    if (!validAddress(address)) throw MailError("mail: galat 'from' address: " + address);
    from = address;
    return *this;
}

Message& Message::addTo(const std::string& address)
{
    if (!validAddress(address)) throw MailError("mail: galat 'to' address: " + address);
    to.push_back(address);
    return *this;
}

Message& Message::addCc(const std::string& address)
{
    if (!validAddress(address)) throw MailError("mail: galat 'cc' address: " + address);
    cc.push_back(address);
    return *this;
}

Message& Message::addBcc(const std::string& address)
{
    if (!validAddress(address)) throw MailError("mail: galat 'bcc' address: " + address);
    bcc.push_back(address);
    return *this;
}

Message& Message::setReplyTo(const std::string& address)
{
    if (!validAddress(address)) throw MailError("mail: galat 'reply-to' address: " + address);
    replyTo = address;
    return *this;
}

Message& Message::setSubject(const std::string& value) { subject = value; return *this; }
Message& Message::setText(const std::string& body) { text = body; return *this; }
Message& Message::setHtml(const std::string& body) { html = body; return *this; }

Message& Message::attach(const Attachment& file)
{
    attachments.push_back(file);
    return *this;
}

Message& Message::attach(const std::string& filename, const std::string& content, const std::string& mime)
{
    attachments.emplace_back(filename, content, mime);
    return *this;
}

Message& Message::addHeader(const std::string& name, const std::string& value)
{
    // naam me CR/LF/':' / control char ho to header injection -> seedha reject
    if (!validHeaderName(name)) throw MailError("mail: galat header name: " + name);
    extraHeaders.emplace_back(name, value);
    return *this;
}

Message& Message::setEncoding(Encoding value) { encoding = value; return *this; }
Message& Message::setMessageId(const std::string& id) { messageId = id; return *this; }
Message& Message::setDate(const std::string& value) { date = value; return *this; }

// ---- queries ----

std::vector<std::string> Message::recipients() const
{
    std::vector<std::string> out = to;
    out.insert(out.end(), cc.begin(), cc.end());
    out.insert(out.end(), bcc.begin(), bcc.end());
    return out;
}

bool Message::isMultipart() const
{
    return !attachments.empty() || (!text.empty() && !html.empty());
}

std::string Message::ensureBoundary() const
{
    if (boundary_.empty()) boundary_ = randomBoundary("");
    return boundary_;
}

std::string Message::ensureBoundaryAlt() const
{
    if (boundaryAlt_.empty()) boundaryAlt_ = randomBoundary("_alt");
    return boundaryAlt_;
}

std::string Message::boundary() const { return ensureBoundary(); }

std::string Message::contentType() const
{
    if (!attachments.empty()) {
        return "multipart/mixed; boundary=\"" + ensureBoundary() + "\"";
    }
    if (!text.empty() && !html.empty()) {
        return "multipart/alternative; boundary=\"" + ensureBoundary() + "\"";
    }
    if (!html.empty()) return "text/html; charset=UTF-8";
    return "text/plain; charset=UTF-8";
}

// ---- parts ----

std::string Message::textPart(const std::string& subtype, const std::string& content) const
{
    std::string out;
    out += "Content-Type: text/" + subtype + "; charset=UTF-8\r\n";
    const bool useBase64 = (encoding == Encoding::Base64);
    out += useBase64 ? "Content-Transfer-Encoding: base64\r\n" : "Content-Transfer-Encoding: quoted-printable\r\n";
    out += "\r\n";
    out += useBase64 ? encodeBase64(content) : encodeQuotedPrintable(content);
    out += "\r\n";
    return out;
}

std::string Message::attachmentPart(const Attachment& file) const
{
    const std::string mime = file.mime.empty() ? "application/octet-stream" : sanitizeHeaderValue(file.mime);
    std::string out;
    out += "Content-Type: " + mime + "; name=" + quoteParam(file.filename) + "\r\n";
    out += "Content-Transfer-Encoding: base64\r\n";
    out += "Content-Disposition: attachment; filename=" + quoteParam(file.filename) + "\r\n";
    out += "\r\n";
    out += encodeBase64(file.content, 76);
    out += "\r\n";
    return out;
}

// ---- headers ----

std::string Message::headers() const
{
    std::ostringstream out;

    out << foldHeader("From", from);
    if (!to.empty()) out << foldHeader("To", joinList(to, ", "));
    if (!cc.empty()) out << foldHeader("Cc", joinList(cc, ", "));
    if (!replyTo.empty()) out << foldHeader("Reply-To", replyTo);
    out << foldHeader("Subject", encodeWord(sanitizeHeaderValue(subject)));

    const std::string dateValue = date.empty() ? rfc5322Date(std::time(nullptr)) : date;
    out << foldHeader("Date", dateValue);

    std::string id = messageId;
    if (id.empty()) {
        const std::size_t at = from.find('@');
        std::string domain = (at == std::string::npos) ? "nova.local" : from.substr(at + 1);
        // "Alice <alice@example.com>" me domain ke aakhir me '>' aa jata tha
        // -> "<uuid@example.com>>" jaisa galat Message-ID.
        while (!domain.empty()
               && (domain.back() == '>' || domain.back() == ' ' || domain.back() == '\t'
                   || domain.back() == '\r' || domain.back() == '\n')) {
            domain.pop_back();
        }
        if (domain.empty()) domain = "nova.local";
        id = Uuid::v4().toString() + "@" + domain;
    }
    out << foldHeader("Message-ID", "<" + id + ">");

    out << foldHeader("MIME-Version", "1.0");
    out << foldHeader("Content-Type", contentType());
    if (!isMultipart()) {
        out << foldHeader("Content-Transfer-Encoding",
                          encoding == Encoding::Base64 ? "base64" : "quoted-printable");
    }
    out << foldHeader("X-Mailer", "nova-framework");

    for (const auto& entry : extraHeaders) {
        // extraHeaders public hai — direct push_back se aaya kharab naam bhi yahan drop
        if (!validHeaderName(entry.first)) continue;
        out << foldHeader(entry.first, entry.second);
    }
    return out.str();
}

// ---- body ----

std::string Message::body() const
{
    const bool hasText = !text.empty();
    const bool hasHtml = !html.empty();
    const bool mixed = !attachments.empty();
    const bool alternative = hasText && hasHtml;

    if (!mixed && !alternative) {
        // single part: Content-Type/CTE headers already headers() me hain, yahan sirf body
        const std::string& content = hasHtml ? html : text;
        return (encoding == Encoding::Base64 ? encodeBase64(content) : encodeQuotedPrintable(content)) + "\r\n";
    }

    const std::string b = ensureBoundary();
    std::ostringstream out;

    if (!mixed) {
        // sirf text + html: top-level hi multipart/alternative hai
        out << "--" << b << "\r\n" << textPart("plain", text);
        out << "--" << b << "\r\n" << textPart("html", html);
        out << "--" << b << "--\r\n";
        return out.str();
    }

    // multipart/mixed ke andar: pehle body part (alternative ya single), phir attachments
    if (alternative) {
        const std::string alt = ensureBoundaryAlt();
        out << "--" << b << "\r\n";
        out << "Content-Type: multipart/alternative; boundary=\"" << alt << "\"\r\n\r\n";
        out << "--" << alt << "\r\n" << textPart("plain", text);
        out << "--" << alt << "\r\n" << textPart("html", html);
        out << "--" << alt << "--\r\n";
    } else {
        out << "--" << b << "\r\n";
        out << (hasHtml ? "Content-Type: text/html; charset=UTF-8\r\n"
                        : "Content-Type: text/plain; charset=UTF-8\r\n");
        const bool useBase64 = (encoding == Encoding::Base64);
        out << (useBase64 ? "Content-Transfer-Encoding: base64\r\n" : "Content-Transfer-Encoding: quoted-printable\r\n");
        out << "\r\n";
        const std::string& content = hasHtml ? html : text;
        out << (useBase64 ? encodeBase64(content) : encodeQuotedPrintable(content)) << "\r\n";
    }

    for (const auto& file : attachments) {
        out << "--" << b << "\r\n" << attachmentPart(file);
    }
    out << "--" << b << "--\r\n";
    return out.str();
}

std::string Message::toRaw(bool includeBcc) const
{
    if (to.empty() && cc.empty() && bcc.empty()) {
        throw MailError("mail: koi recipient nahi (to/cc/bcc khali hai)");
    }
    if (from.empty()) {
        throw MailError("mail: 'from' address khali hai");
    }

    std::string out = headers();
    if (includeBcc && !bcc.empty()) {
        out += foldHeader("Bcc", joinList(bcc, ", "));
    }
    out += kCrlf;
    out += body();
    return out;
}

} // namespace Mail
} // namespace nova
