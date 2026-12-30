#pragma once

#include <cstddef>
#include <ctime>
#include <string>
#include <utility>
#include <vector>

#include <nova/Mail/MailError.hpp>

namespace nova {
namespace Mail {

// ============================================================
//  nova::Mail::Message — ek email (RFC 5322 + MIME)
//
//  Usage:
//      nova::Mail::Message msg;
//      msg.from = "nova@example.com";
//      msg.to.push_back("user@example.com");
//      msg.subject = "Namaste";
//      msg.text = "Hello from Nova";
//      msg.attach("report.txt", "data...", "text/plain");
//      std::string raw = msg.toRaw();     // poora message (headers + CRLF + body)
//
//  Body me text + html dono ho -> multipart/alternative,
//  attachment ho -> multipart/mixed.
// ============================================================

// ---- MIME helpers (sab CRLF use karte hain) ----
std::string encodeQuotedPrintable(const std::string& text);                 // soft line breaks 76 col
std::string encodeBase64(const std::string& bytes, std::size_t lineLength = 76);
std::string foldHeader(const std::string& name, const std::string& value);  // "Name: value\r\n" (folded)
std::string encodeWord(const std::string& text);                            // RFC 2047 =?UTF-8?B?..?=
std::string sanitizeHeaderValue(const std::string& value);                  // CR/LF -> space (injection rokta hai)
std::string rfc5322Date(std::time_t when);                                  // "Wed, 30 Dec 2026 04:33:14 +0000"
bool needsEncodedWord(const std::string& text);                             // non-ASCII hai?

// ek attachment: filename + bytes + mime
struct Attachment {
    std::string filename;
    std::string content;                                    // raw bytes
    std::string mime = "application/octet-stream";

    Attachment() = default;
    Attachment(std::string name, std::string data, std::string type = "application/octet-stream")
        : filename(std::move(name)), content(std::move(data)), mime(std::move(type))
    {
    }
};

class Message {
public:
    // body ka transfer encoding. Auto = text -> quoted-printable, attachment -> base64.
    enum class Encoding { Auto, QuotedPrintable, Base64 };

    // ---- data ----
    std::string from;
    std::vector<std::string> to;
    std::vector<std::string> cc;
    std::vector<std::string> bcc;
    std::string replyTo;
    std::string subject;
    std::string text;                                       // text/plain body
    std::string html;                                       // text/html body
    std::vector<Attachment> attachments;
    std::vector<std::pair<std::string, std::string>> extraHeaders;   // extra headers
    Encoding encoding = Encoding::Auto;
    std::string messageId;                                  // khali ho to Uuid se banega
    std::string date;                                       // khali ho to abhi ka time

    // ---- fluent setters ----
    Message& setFrom(const std::string& address);
    Message& addTo(const std::string& address);
    Message& addCc(const std::string& address);
    Message& addBcc(const std::string& address);
    Message& setReplyTo(const std::string& address);
    Message& setSubject(const std::string& value);
    Message& setText(const std::string& body);
    Message& setHtml(const std::string& body);
    Message& attach(const Attachment& file);
    Message& attach(const std::string& filename, const std::string& content,
                    const std::string& mime = "application/octet-stream");
    Message& addHeader(const std::string& name, const std::string& value);
    Message& setEncoding(Encoding value);
    Message& setMessageId(const std::string& id);
    Message& setDate(const std::string& value);

    // ---- queries ----
    bool hasAttachments() const { return !attachments.empty(); }
    bool hasBody() const { return !text.empty() || !html.empty(); }
    std::vector<std::string> recipients() const;             // to + cc + bcc
    bool isMultipart() const;                                // alternative ya mixed?
    std::string boundary() const;                            // multipart boundary (cache hoti hai)
    std::string contentType() const;                         // top-level Content-Type value

    // ---- build ----
    // Poora message: headers + "\r\n" + body. includeBcc=false se Bcc header hatta
    // jata hai (SMTP bhejne ke waqt RFC 5322 wahi maangta hai).
    std::string toRaw(bool includeBcc = true) const;
    std::string headers() const;                             // sirf header block
    std::string body() const;                                // sirf body (multipart ho to parts)

private:
    mutable std::string boundary_;
    mutable std::string boundaryAlt_;
    std::string textPart(const std::string& subtype, const std::string& content) const;
    std::string attachmentPart(const Attachment& file) const;
    std::string ensureBoundary() const;
    std::string ensureBoundaryAlt() const;
};

} // namespace Mail
} // namespace nova
