// ============================================================
//  nova::Mail + nova::Notifications self-check
//  - message building (headers, CRLF, QP, base64 attachment decode-back)
//  - MailBuilder + template bodies (nova::Template + Json)
//  - SMTP dialogue ek chhote fake server ke saath (127.0.0.1, ephemeral port)
//  - error path (server 5xx -> MailError with code + reply)
//  - notification dispatch (mail channel + custom channel)
// ============================================================

#include <nova/Mail.hpp>
#include <nova/Notification.hpp>
#include <nova/Encoding/Base64.hpp>
#include <nova/File/Directory.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Test.hpp>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <unistd.h>
#endif

using namespace nova;
using nova::Mail::Message;

namespace {

// ---- chhote helpers ----

std::size_t countOf(const std::string& haystack, const std::string& needle)
{
    if (needle.empty()) return 0;
    std::size_t n = 0;
    std::size_t at = haystack.find(needle);
    while (at != std::string::npos) {
        ++n;
        at = haystack.find(needle, at + needle.size());
    }
    return n;
}

// text ke LF ko CRLF bana do (QP hamesha CRLF deta hai)
std::string toCrlf(const std::string& text)
{
    std::string out;
    for (char c : text) {
        if (c == '\n') out += "\r\n"; else if (c != '\r') out += c;
    }
    return out;
}

std::string decodeQuotedPrintable(const std::string& text);   // niche define hota hai

// QP decode karke aakhir ka CRLF hata do (part ke baad ek CRLF aata hai)
std::string qpBodyText(const std::string& encoded)
{
    std::string out = decodeQuotedPrintable(encoded);
    while (out.size() >= 2 && out.compare(out.size() - 2, 2, "\r\n") == 0) out.erase(out.size() - 2);
    return out;
}

bool hasLoneLf(const std::string& text)
{
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\n' && (i == 0 || text[i - 1] != '\r')) return true;
    }
    return false;
}

// test ke andar hi ek chhota quoted-printable decoder (round-trip check ke liye)
std::string decodeQuotedPrintable(const std::string& text)
{
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '=') {
            out += text[i];
            continue;
        }
        if (i + 2 < text.size() && text[i + 1] == '\r' && text[i + 2] == '\n') {
            i += 2;                       // soft line break
            continue;
        }
        if (i + 2 < text.size()) {
            const std::string hex = text.substr(i + 1, 2);
            char* end = nullptr;
            const long value = std::strtol(hex.c_str(), &end, 16);
            if (end == hex.c_str() + 2) {
                out += static_cast<char>(value);
                i += 2;
                continue;
            }
        }
        out += '=';
    }
    return out;
}

// ---- fake SMTP server (ek connection, 127.0.0.1 par ephemeral port) ----

#if defined(_WIN32)
using Sock = SOCKET;
const Sock kBad = INVALID_SOCKET;
void netInit()
{
    static bool done = false;
    if (!done) {
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
        done = true;
    }
}
void netClose(Sock fd) { ::closesocket(fd); }
#else
using Sock = int;
const Sock kBad = -1;
void netInit() {}
void netClose(Sock fd) { ::close(fd); }
#endif

struct FakeSmtp {
    Sock listenFd = kBad;
    int port = 0;
    std::thread worker;
    std::mutex mutex;
    std::string data;                       // DATA block (dot-stuffed, jaisa aaya)
    std::string payload;                    // DATA block (dot-unstuffed)
    std::vector<std::string> commands;      // jo commands server ne dekhe
    bool rejectRcpt = false;

    bool sendLine(Sock fd, const std::string& line) const
    {
        const std::string out = line + "\r\n";
        std::size_t sent = 0;
        while (sent < out.size()) {
            const int n = static_cast<int>(::send(fd, out.data() + sent,
                                                  static_cast<int>(out.size() - sent), 0));
            if (n <= 0) return false;
            sent += static_cast<std::size_t>(n);
        }
        return true;
    }

    bool start()
    {
        netInit();
        listenFd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (listenFd == kBad) return false;
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = ::htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;                                  // ephemeral
        if (::bind(listenFd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) return false;
        if (::listen(listenFd, 1) != 0) return false;
        sockaddr_in bound{};
        socklen_t len = sizeof bound;
        if (::getsockname(listenFd, reinterpret_cast<sockaddr*>(&bound), &len) != 0) return false;
        port = ::ntohs(bound.sin_port);
        return port > 0;
    }

    void handle()
    {
        const Sock fd = ::accept(listenFd, nullptr, nullptr);
        if (fd == kBad) return;

        sendLine(fd, "220 fake.nova.test ESMTP ready");
        std::string buffer;
        bool inData = false;
        int authLoginStep = 0;          // 1 = username chahiye, 2 = password chahiye
        std::string dataBlock;

        for (;;) {
            char chunk[1024];
            const int n = static_cast<int>(::recv(fd, chunk, sizeof chunk, 0));
            if (n <= 0) break;
            buffer.append(chunk, static_cast<std::size_t>(n));

            bool keepGoing = true;
            for (;;) {
                const std::size_t nl = buffer.find("\r\n");
                if (nl == std::string::npos) break;
                const std::string line = buffer.substr(0, nl);
                buffer.erase(0, nl + 2);

                if (inData) {
                    if (line == ".") {
                        inData = false;
                        {
                            std::lock_guard<std::mutex> lock(mutex);
                            payload = dataBlock;
                            dataBlock.clear();
                        }
                        sendLine(fd, "250 2.0.0 queued as FAKE123");
                    } else {
                        // dot-unstuffing
                        dataBlock += (line.size() > 1 && line[0] == '.') ? line.substr(1) : line;
                        dataBlock += "\r\n";
                        // raw (stuffed) bhi yaad rakho
                        {
                            std::lock_guard<std::mutex> lock(mutex);
                            data += line + "\r\n";
                        }
                    }
                    continue;
                }

                {
                    std::lock_guard<std::mutex> lock(mutex);
                    commands.push_back(line);
                }

                if (authLoginStep == 1) {
                    authLoginStep = 2;
                    sendLine(fd, "334 UGFzc3dvcmQ6");
                    continue;
                }
                if (authLoginStep == 2) {
                    authLoginStep = 0;
                    sendLine(fd, "235 2.7.0 authenticated");
                    continue;
                }

                const std::string upper = [&line]() {
                    std::string u = line;
                    for (char& c : u) {
                        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
                    }
                    return u;
                }();

                if (upper.rfind("EHLO", 0) == 0 || upper.rfind("HELO", 0) == 0) {
                    sendLine(fd, "250-fake.nova.test");
                    sendLine(fd, "250-AUTH LOGIN PLAIN");
                    sendLine(fd, "250 OK");
                } else if (upper.rfind("AUTH LOGIN", 0) == 0) {
                    authLoginStep = 1;
                    sendLine(fd, "334 VXNlcm5hbWU6");
                } else if (upper.rfind("AUTH PLAIN", 0) == 0) {
                    sendLine(fd, "235 2.7.0 authenticated");
                } else if (upper.rfind("MAIL FROM", 0) == 0) {
                    sendLine(fd, "250 2.1.0 sender ok");
                } else if (upper.rfind("RCPT TO", 0) == 0) {
                    sendLine(fd, rejectRcpt ? "550 5.1.1 no such user here" : "250 2.1.5 recipient ok");
                } else if (upper.rfind("DATA", 0) == 0) {
                    inData = true;
                    sendLine(fd, "354 End data with <CR><LF>.<CR><LF>");
                } else if (upper.rfind("QUIT", 0) == 0) {
                    sendLine(fd, "221 2.0.0 bye");
                    keepGoing = false;
                } else {
                    sendLine(fd, "500 5.5.1 unknown command");
                }
                if (!keepGoing) break;
            }
            if (!keepGoing) break;
        }
        netClose(fd);
    }

    void join()
    {
        if (worker.joinable()) worker.join();
        if (listenFd != kBad) {
            netClose(listenFd);
            listenFd = kBad;
        }
    }

    std::string dataSnapshot()
    {
        std::lock_guard<std::mutex> lock(mutex);
        return data;
    }
};

std::vector<std::string> commandsSnapshot(FakeSmtp& server)
{
    std::lock_guard<std::mutex> lock(server.mutex);
    return server.commands;
}

bool hasCommand(const std::vector<std::string>& commands, const std::string& prefix)
{
    for (const auto& c : commands) {
        if (c.rfind(prefix, 0) == 0) return true;
    }
    return false;
}

Message sampleMessage()
{
    Message msg;
    msg.from = "nova@example.com";
    msg.to.push_back("ravi@example.com");
    msg.subject = "Order shipped";
    msg.text = "Namaste Ravi,\nAapka order #42 bhej diya gaya hai.\n";
    return msg;
}

} // namespace

NOVA_TEST_MAIN("nova Mail + Notifications")

// ============================================================
//  1. MIME helpers
// ============================================================
{
    NOVA_CHECK_STR_EQ(Mail::encodeQuotedPrintable("Hello = world"), "Hello =3D world");
    NOVA_CHECK_STR_EQ(Mail::encodeQuotedPrintable("a\tb"), "a\tb");
    NOVA_CHECK_STR_EQ(Mail::encodeQuotedPrintable("line1\nline2"), "line1\r\nline2");
    NOVA_CHECK_STR_EQ(Mail::encodeQuotedPrintable("trailing "), "trailing=20");
    NOVA_CHECK_STR_EQ(Mail::encodeQuotedPrintable("caf\xC3\xA9"), "caf=C3=A9");

    // round-trip: QP encode -> decode -> wahi text
    const std::string original = "Namaste = Ravi, aapka order #42 ready hai.\n"
                                 "Line 2 with = and =3D literal.\n";
    const std::string encoded = Mail::encodeQuotedPrintable(original);
    NOVA_CHECK_STR_EQ(decodeQuotedPrintable(encoded), toCrlf(original));

    // 76 column se lambi line soft break leti hai
    std::string longLine(300, 'x');
    const std::string longEncoded = Mail::encodeQuotedPrintable(longLine);
    NOVA_CHECK_TRUE(longEncoded.find("=\r\n") != std::string::npos);
    NOVA_CHECK_STR_EQ(qpBodyText(longEncoded), toCrlf(longLine));

    // base64 76 char par wrap
    const std::string wrapped = Mail::encodeBase64(std::string(200, 'a'));
    NOVA_CHECK_TRUE(wrapped.find("\r\n") != std::string::npos);
    NOVA_CHECK_TRUE(wrapped.find("\r\n\r\n") == std::string::npos);
    NOVA_CHECK_STR_EQ(Base64::decode(wrapped), std::string(200, 'a'));

    // RFC 2047 encoded word
    NOVA_CHECK_STR_EQ(Mail::encodeWord("Plain subject"), "Plain subject");
    const std::string word = Mail::encodeWord("Namaste \xE2\x9C\x93");
    NOVA_CHECK_TRUE(word.rfind("=?UTF-8?B?", 0) == 0);
    NOVA_CHECK_TRUE(word.find("?=") != std::string::npos);
    const std::string inner = word.substr(10, word.find("?=") - 10);
    NOVA_CHECK_STR_EQ(Base64::decode(inner), "Namaste \xE2\x9C\x93");
    NOVA_CHECK_TRUE(Mail::needsEncodedWord("caf\xC3\xA9"));
    NOVA_CHECK_FALSE(Mail::needsEncodedWord("cafe"));

    // header injection: CRLF hata diya jata hai
    NOVA_CHECK_STR_EQ(Mail::sanitizeHeaderValue("a\r\nBcc: evil@x.com"), "a Bcc: evil@x.com");
    NOVA_CHECK_STR_EQ(Mail::sanitizeHeaderValue("plain"), "plain");

    // date RFC 5322 shape
    const std::string date = Mail::rfc5322Date(1798614794);
    NOVA_CHECK_TRUE(date.find(", ") != std::string::npos);
    NOVA_CHECK_TRUE(date.find(" +0000") != std::string::npos);
    NOVA_CHECK_EQ(date.size(), static_cast<std::size_t>(31));

    // folding: lambi header value " " se continue hoti hai
    std::string longValue;
    for (int i = 0; i < 30; ++i) longValue += "user" + std::to_string(i) + "@example.com ";
    const std::string folded = Mail::foldHeader("To", longValue);
    NOVA_CHECK_TRUE(folded.find("\r\n ") != std::string::npos);
    NOVA_CHECK_FALSE(hasLoneLf(folded));
    NOVA_CHECK_TRUE(folded.rfind("To: ", 0) == 0);
    NOVA_CHECK_STR_EQ(Mail::foldHeader("X-Small", "value"), "X-Small: value\r\n");
}

// ============================================================
//  2. Message building — headers + CRLF
// ============================================================
{
    Message msg = sampleMessage();
    msg.cc.push_back("cc@example.com");
    msg.bcc.push_back("bcc@example.com");
    msg.replyTo = "support@example.com";
    msg.date = "Wed, 30 Dec 2026 04:33:14 +0000";
    msg.messageId = "abc123@example.com";

    const std::string raw = msg.toRaw();

    NOVA_CHECK_TRUE(raw.rfind("From: nova@example.com\r\n", 0) == 0);
    NOVA_CHECK_TRUE(raw.find("\r\nTo: ravi@example.com\r\n") != std::string::npos);
    NOVA_CHECK_TRUE(raw.find("\r\nCc: cc@example.com\r\n") != std::string::npos);
    NOVA_CHECK_TRUE(raw.find("\r\nBcc: bcc@example.com\r\n") != std::string::npos);
    NOVA_CHECK_TRUE(raw.find("\r\nReply-To: support@example.com\r\n") != std::string::npos);
    NOVA_CHECK_TRUE(raw.find("\r\nSubject: Order shipped\r\n") != std::string::npos);
    NOVA_CHECK_TRUE(raw.find("\r\nDate: Wed, 30 Dec 2026 04:33:14 +0000\r\n") != std::string::npos);
    NOVA_CHECK_TRUE(raw.find("\r\nMessage-ID: <abc123@example.com>\r\n") != std::string::npos);
    NOVA_CHECK_TRUE(raw.find("\r\nMIME-Version: 1.0\r\n") != std::string::npos);
    NOVA_CHECK_TRUE(raw.find("\r\nContent-Type: text/plain; charset=UTF-8\r\n") != std::string::npos);
    NOVA_CHECK_TRUE(raw.find("\r\nContent-Transfer-Encoding: quoted-printable\r\n") != std::string::npos);
    NOVA_CHECK_TRUE(raw.find("X-Mailer: nova-framework") != std::string::npos);

    // poora message CRLF-only hai
    NOVA_CHECK_FALSE(hasLoneLf(raw));
    // header block ke baad khaali line
    NOVA_CHECK_TRUE(raw.find("\r\n\r\n") != std::string::npos);

    // bcc header optional hai (SMTP bhejte waqt nahi jata)
    const std::string withoutBcc = msg.toRaw(false);
    NOVA_CHECK_TRUE(withoutBcc.find("Bcc:") == std::string::npos);
    NOVA_CHECK_TRUE(withoutBcc.find("To: ravi@example.com") != std::string::npos);

    // body QP decode karke wapas original text
    const std::size_t split = raw.find("\r\n\r\n");
    NOVA_CHECK_TRUE(split != std::string::npos);
    const std::string body = raw.substr(split + 4);
    NOVA_CHECK_STR_EQ(qpBodyText(body), qpBodyText(toCrlf(msg.text)));

    // recipients() to+cc+bcc deta hai
    NOVA_CHECK_EQ(msg.recipients().size(), static_cast<std::size_t>(3));
    NOVA_CHECK_TRUE(msg.isMultipart() == false);
    NOVA_CHECK_STR_EQ(msg.contentType(), "text/plain; charset=UTF-8");

    // header injection subject me
    Message evil;
    evil.from = "a@b.com";
    evil.to.push_back("c@d.com");
    evil.subject = "Hi\r\nBcc: attacker@evil.com";
    const std::string evilRaw = evil.toRaw();
    NOVA_CHECK_TRUE(evilRaw.find("\r\nBcc: attacker") == std::string::npos);
    NOVA_CHECK_TRUE(evilRaw.find("Subject: Hi Bcc: attacker@evil.com") != std::string::npos);

    // non-ASCII subject encode hota hai
    Message uni;
    uni.from = "a@b.com";
    uni.to.push_back("c@d.com");
    uni.subject = "Namaste \xE2\x9C\x93";
    const std::string uniRaw = uni.toRaw();
    NOVA_CHECK_TRUE(uniRaw.find("Subject: =?UTF-8?B?") != std::string::npos);

    // custom headers
    Message custom = sampleMessage();
    custom.addHeader("X-Trace-Id", "trace-9");
    NOVA_CHECK_TRUE(custom.toRaw().find("\r\nX-Trace-Id: trace-9\r\n") != std::string::npos);

    // validation
    Message bad;
    bad.from = "a@b.com";
    NOVA_CHECK_THROWS(bad.toRaw());
    Message badFrom;
    badFrom.to.push_back("x@y.com");
    NOVA_CHECK_THROWS(badFrom.toRaw());

    // auto message id + date
    const std::string autoRaw = sampleMessage().toRaw();
    NOVA_CHECK_TRUE(autoRaw.find("Message-ID: <") != std::string::npos);
    NOVA_CHECK_TRUE(autoRaw.find("\r\nDate: ") != std::string::npos);
    NOVA_CHECK_TRUE(autoRaw.find("+0000") != std::string::npos);
}

// ============================================================
//  3. Attachments + multipart/mixed + base64 decode-back
// ============================================================
{
    Message msg = sampleMessage();
    const std::string binary = std::string("\x00\x01\x02\x03 hello \xFF\xFE", 13);
    msg.attach("data.bin", binary, "application/octet-stream");
    msg.attach("notes.txt", "line one\nline two\n", "text/plain");

    const std::string raw = msg.toRaw();
    NOVA_CHECK_TRUE(msg.hasAttachments());
    NOVA_CHECK_TRUE(msg.isMultipart());
    NOVA_CHECK_TRUE(raw.find("Content-Type: multipart/mixed; boundary=\"") != std::string::npos);

    const std::string boundary = msg.boundary();
    NOVA_CHECK_TRUE(raw.find("--" + boundary) != std::string::npos);
    NOVA_CHECK_TRUE(raw.find("--" + boundary + "--") != std::string::npos);

    NOVA_CHECK_TRUE(raw.find("Content-Disposition: attachment; filename=\"data.bin\"") != std::string::npos);
    NOVA_CHECK_TRUE(raw.find("Content-Type: application/octet-stream; name=\"data.bin\"") != std::string::npos);
    NOVA_CHECK_TRUE(raw.find("Content-Transfer-Encoding: base64") != std::string::npos);

    // attachment ka base64 nikaal kar wapas decode karo
    const std::string marker = "Content-Disposition: attachment; filename=\"data.bin\"\r\n\r\n";
    const std::size_t at = raw.find(marker);
    NOVA_CHECK_TRUE(at != std::string::npos);
    const std::size_t nextBoundary = raw.find("--" + boundary, at);
    NOVA_CHECK_TRUE(nextBoundary != std::string::npos);
    const std::string encoded = raw.substr(at + marker.size(), nextBoundary - at - marker.size());
    NOVA_CHECK_STR_EQ(Base64::decode(encoded), binary);

    // text part still present inside mixed
    NOVA_CHECK_TRUE(raw.find("Content-Type: text/plain; charset=UTF-8") != std::string::npos);
    NOVA_CHECK_FALSE(hasLoneLf(raw));

    // sirf attachment, koi body nahi
    Message onlyFile;
    onlyFile.from = "a@b.com";
    onlyFile.to.push_back("c@d.com");
    onlyFile.attach("a.txt", "abc", "text/plain");
    NOVA_CHECK_TRUE(onlyFile.toRaw().find("multipart/mixed") != std::string::npos);

    // filename me quote/CRLF -> escape ho jata hai
    Message weird;
    weird.from = "a@b.com";
    weird.to.push_back("c@d.com");
    weird.attach("we\"ird\r\n.txt", "x");
    const std::string weirdRaw = weird.toRaw();
    NOVA_CHECK_TRUE(weirdRaw.find("filename=\"we\\\"ird .txt\"") != std::string::npos);
}

// ============================================================
//  4. multipart/alternative (text + html)
// ============================================================
{
    Message msg = sampleMessage();
    msg.html = "<h1>Namaste</h1><p>Order ready hai.</p>";

    const std::string raw = msg.toRaw();
    NOVA_CHECK_TRUE(raw.find("Content-Type: multipart/alternative; boundary=\"") != std::string::npos);
    NOVA_CHECK_TRUE(raw.find("Content-Type: text/plain; charset=UTF-8") != std::string::npos);
    NOVA_CHECK_TRUE(raw.find("Content-Type: text/html; charset=UTF-8") != std::string::npos);
    NOVA_CHECK_TRUE(raw.find("--" + msg.boundary() + "--") != std::string::npos);
    NOVA_CHECK_FALSE(hasLoneLf(raw));

    // html part QP me encode hota hai
    const std::size_t htmlAt = raw.find("Content-Type: text/html; charset=UTF-8");
    const std::size_t htmlBody = raw.find("\r\n\r\n", htmlAt);
    NOVA_CHECK_TRUE(htmlBody != std::string::npos);
    const std::size_t end = raw.find("--" + msg.boundary(), htmlBody);
    const std::string htmlEncoded = raw.substr(htmlBody + 4, end - htmlBody - 4);
    NOVA_CHECK_STR_EQ(qpBodyText(htmlEncoded), qpBodyText(toCrlf(msg.html)));

    // base64 body encoding
    Message b64 = sampleMessage();
    b64.encoding = Message::Encoding::Base64;
    const std::string b64Raw = b64.toRaw();
    NOVA_CHECK_TRUE(b64Raw.find("Content-Transfer-Encoding: base64") != std::string::npos);
    const std::size_t bodyAt = b64Raw.find("\r\n\r\n");
    NOVA_CHECK_STR_EQ(Base64::decode(b64Raw.substr(bodyAt + 4)), b64.text);

    // text + html + attachment -> mixed ke andar alternative
    Message both = sampleMessage();
    both.html = "<p>hi</p>";
    both.attach("a.txt", "abc", "text/plain");
    const std::string bothRaw = both.toRaw();
    NOVA_CHECK_TRUE(bothRaw.find("Content-Type: multipart/mixed; boundary=\"") != std::string::npos);
    NOVA_CHECK_TRUE(bothRaw.find("multipart/alternative; boundary=\"") != std::string::npos);
    NOVA_CHECK_EQ(countOf(bothRaw, "Content-Disposition: attachment"), static_cast<std::size_t>(1));
}

// ============================================================
//  5. MailBuilder + template bodies
// ============================================================
{
    const Message built = Mail::MailBuilder()
                              .from("nova@example.com")
                              .to("ravi@example.com")
                              .cc("boss@example.com")
                              .bcc("audit@example.com")
                              .replyTo("support@example.com")
                              .subject("Aapka order")
                              .text("plain body")
                              .html("<b>html body</b>")
                              .attach("bill.txt", "Rs 100", "text/plain")
                              .header("X-App", "nova")
                              .build();

    NOVA_CHECK_STR_EQ(built.from, "nova@example.com");
    NOVA_CHECK_EQ(built.to.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(built.to[0], "ravi@example.com");
    NOVA_CHECK_EQ(built.cc.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(built.bcc.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(built.replyTo, "support@example.com");
    NOVA_CHECK_STR_EQ(built.subject, "Aapka order");
    NOVA_CHECK_STR_EQ(built.text, "plain body");
    NOVA_CHECK_STR_EQ(built.html, "<b>html body</b>");
    NOVA_CHECK_EQ(built.attachments.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(built.attachments[0].filename, "bill.txt");
    NOVA_CHECK_EQ(built.extraHeaders.size(), static_cast<std::size_t>(1));

    // template source se text body (escape OFF — text mail me &lt; nahi chahiye)
    const Message tpl = Mail::MailBuilder()
                            .from("nova@example.com")
                            .to("ravi@example.com")
                            .subject("Order")
                            .templateSource("Namaste {{ $name }}, order #{{ $id }} ready hai. {{ $raw }}")
                            .with("name", "Ravi")
                            .with("id", 42)
                            .with("raw", "<b>bold</b>")
                            .build();

    NOVA_CHECK_STR_EQ(tpl.text, "Namaste Ravi, order #42 ready hai. <b>bold</b>");
    NOVA_CHECK_TRUE(tpl.toRaw().find("Namaste Ravi") != std::string::npos);

    // html template + loop
    const Message htmlTpl = Mail::MailBuilder()
                                .from("nova@example.com")
                                .to("ravi@example.com")
                                .subject("Items")
                                .htmlTemplateSource("<ul>@foreach($items as $i)<li>{{ $i }}</li>@endforeach</ul>",
                                                    Json::object({{"items", Json::array({"chai", "samosa"})}}))
                                .build();
    NOVA_CHECK_STR_EQ(htmlTpl.html, "<ul><li>chai</li><li>samosa</li></ul>");

    // templateFile — file se template padho
    TempFile tplFile("nova-mail-tpl");
    tplFile.write("Hi {{ $name }}! Total: {{ $total }}");
    const Message fromFile = Mail::MailBuilder()
                                 .from("nova@example.com")
                                 .to("ravi@example.com")
                                 .subject("File template")
                                 .templateFile(tplFile.path(), Json::object({{"name", "Ravi"}, {"total", 99}}))
                                 .build();
    NOVA_CHECK_STR_EQ(fromFile.text, "Hi Ravi! Total: 99");

    // missing template file -> MailError
    NOVA_CHECK_THROWS(Mail::renderTemplateFile("/no/such/dir/missing.nova", Json::object()));
    NOVA_CHECK_THROWS(Mail::MailBuilder().from("a@b.com").to("c@d.com").subject("x")
                          .templateFile("/no/such/dir/missing.nova").build());

    // renderTemplate direct
    NOVA_CHECK_STR_EQ(Mail::renderTemplate("{{ $a }} + {{ $b }}", Json::object({{"a", 1}, {"b", 2}})), "1 + 2");
    NOVA_CHECK_STR_EQ(Mail::renderTemplate("@if($ok)yes@else no@endif", Json::object({{"ok", true}})), "yes");

    // templateData merge + with()
    const Message merged = Mail::MailBuilder()
                               .from("nova@example.com")
                               .to("ravi@example.com")
                               .subject("Merge")
                               .templateSource("{{ $a }}-{{ $b }}")
                               .templateData(Json::object({{"a", "A"}, {"b", "B"}}))
                               .with("b", "Z")
                               .build();
    NOVA_CHECK_STR_EQ(merged.text, "A-Z");

    // encoding override
    const Message b64 = Mail::MailBuilder()
                            .from("nova@example.com")
                            .to("ravi@example.com")
                            .subject("B64")
                            .text("hello")
                            .encoding(Message::Encoding::Base64)
                            .build();
    NOVA_CHECK_TRUE(b64.toRaw().find("Content-Transfer-Encoding: base64") != std::string::npos);
}

// ============================================================
//  6. Transports — log + sendmail fallback
// ============================================================
{
    auto log = std::make_shared<Mail::LogTransport>();
    NOVA_CHECK_STR_EQ(log->name(), "log");
    NOVA_CHECK_EQ(log->count(), static_cast<std::size_t>(0));
    NOVA_CHECK_THROWS(log->last());

    log->send(sampleMessage());
    NOVA_CHECK_EQ(log->count(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(log->last().subject, "Order shipped");
    log->clear();
    NOVA_CHECK_EQ(log->count(), static_cast<std::size_t>(0));

    // sendmail fallback: directory me .eml file
    const std::string dir = TempFile::uniquePath("nova-mail-out");
    Mail::SendmailTransport sendmail(dir);
    NOVA_CHECK_STR_EQ(sendmail.name(), "sendmail");
    sendmail.send(sampleMessage());
    NOVA_CHECK_EQ(sendmail.writtenFiles().size(), static_cast<std::size_t>(1));
    NOVA_CHECK_TRUE(Directory(dir).exists());

    std::ifstream in(sendmail.writtenFiles()[0], std::ios::binary);
    std::string written((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    NOVA_CHECK_TRUE(written.find("Subject: Order shipped") != std::string::npos);
    NOVA_CHECK_TRUE(written.find("From: nova@example.com") != std::string::npos);
    Directory(dir).removeAll();
    NOVA_CHECK_FALSE(Directory(dir).exists());

    // sendmail fallback: command hook
    std::string capturedRaw;
    Mail::SendmailTransport hooked("", [&capturedRaw](const std::string& raw) { capturedRaw = raw; });
    hooked.send(sampleMessage());
    NOVA_CHECK_TRUE(capturedRaw.find("To: ravi@example.com") != std::string::npos);
    NOVA_CHECK_EQ(hooked.captured().size(), static_cast<std::size_t>(1));
    hooked.clear();
    NOVA_CHECK_EQ(hooked.captured().size(), static_cast<std::size_t>(0));

    // na directory na hook -> error
    Mail::SendmailTransport nothing;
    NOVA_CHECK_THROWS(nothing.send(sampleMessage()));
}

// ============================================================
//  7. SMTP dialogue — fake server on 127.0.0.1
// ============================================================
{
    FakeSmtp server;
    const bool listening = server.start();
    NOVA_CHECK_TRUE(listening);
    NOVA_CHECK_TRUE(server.port > 0);

    if (listening) {
        server.worker = std::thread([&server]() { server.handle(); });

        Mail::SmtpConfig cfg;
        cfg.host = "127.0.0.1";
        cfg.port = server.port;
        cfg.username = "nova";
        cfg.password = "secret";
        cfg.authMethod = "login";
        cfg.timeoutSeconds = 10;

        Message msg = sampleMessage();
        msg.bcc.push_back("hidden@example.com");
        msg.text = "Namaste\n.hidden line starts with a dot\nEnd.\n";

        Mail::SmtpClient client(cfg);
        NOVA_CHECK_FALSE(client.connected());
        client.send(msg);
        NOVA_CHECK_FALSE(client.connected());

        server.join();

        const std::vector<std::string> cmds = commandsSnapshot(server);
        NOVA_CHECK_TRUE(hasCommand(cmds, "EHLO localhost"));
        NOVA_CHECK_TRUE(hasCommand(cmds, "AUTH LOGIN"));
        NOVA_CHECK_TRUE(hasCommand(cmds, "MAIL FROM:<nova@example.com>"));
        NOVA_CHECK_TRUE(hasCommand(cmds, "RCPT TO:<ravi@example.com>"));
        NOVA_CHECK_TRUE(hasCommand(cmds, "RCPT TO:<hidden@example.com>"));
        NOVA_CHECK_TRUE(hasCommand(cmds, "DATA"));
        NOVA_CHECK_TRUE(hasCommand(cmds, "QUIT"));
        NOVA_CHECK_FALSE(hasCommand(cmds, "STARTTLS"));

        // username/password base64 me gaye
        NOVA_CHECK_TRUE(hasCommand(cmds, Base64::encode("nova")));
        NOVA_CHECK_TRUE(hasCommand(cmds, Base64::encode("secret")));

        // server ko message mila — headers + dot-stuffing
        const std::string got = server.dataSnapshot();
        NOVA_CHECK_TRUE(got.find("Subject: Order shipped") != std::string::npos);
        NOVA_CHECK_TRUE(got.find("From: nova@example.com") != std::string::npos);
        NOVA_CHECK_TRUE(got.find("To: ravi@example.com") != std::string::npos);
        NOVA_CHECK_TRUE(got.find("..hidden line starts with a dot") != std::string::npos);
        NOVA_CHECK_TRUE(got.find("Bcc:") == std::string::npos);       // bcc header nahi jaata
        NOVA_CHECK_TRUE(got.find("MIME-Version: 1.0") != std::string::npos);

        // transcript me dono taraf ki baatein hain
        const std::vector<std::string>& transcript = client.transcript();
        NOVA_CHECK_TRUE(transcript.size() > 6);
        bool sawGreeting = false;
        for (const auto& line : transcript) {
            if (line.find("220 fake.nova.test") != std::string::npos) sawGreeting = true;
        }
        NOVA_CHECK_TRUE(sawGreeting);
        NOVA_CHECK_EQ(client.lastCode(), 221);
    }
}

// ============================================================
//  8. SMTP — AUTH PLAIN + error path (5xx)
// ============================================================
{
    // AUTH PLAIN
    FakeSmtp plainServer;
    const bool ok = plainServer.start();
    NOVA_CHECK_TRUE(ok);
    if (ok) {
        plainServer.worker = std::thread([&plainServer]() { plainServer.handle(); });

        Mail::SmtpConfig cfg;
        cfg.host = "127.0.0.1";
        cfg.port = plainServer.port;
        cfg.username = "plainuser";
        cfg.password = "plainpass";
        cfg.authMethod = "plain";

        Mail::SmtpClient client(cfg);
        client.send(sampleMessage());
        plainServer.join();

        const std::vector<std::string> cmds = commandsSnapshot(plainServer);
        bool sawPlain = false;
        for (const auto& c : cmds) {
            if (c.rfind("AUTH PLAIN ", 0) == 0) {
                sawPlain = true;
                NOVA_CHECK_STR_EQ(Base64::decode(c.substr(11)), std::string("\0plainuser\0plainpass", 20));
            }
        }
        NOVA_CHECK_TRUE(sawPlain);
    }

    // 5xx -> MailError with code + server reply
    FakeSmtp rejecting;
    rejecting.rejectRcpt = true;
    const bool ok2 = rejecting.start();
    NOVA_CHECK_TRUE(ok2);
    if (ok2) {
        rejecting.worker = std::thread([&rejecting]() { rejecting.handle(); });

        Mail::SmtpConfig cfg;
        cfg.host = "127.0.0.1";
        cfg.port = rejecting.port;
        cfg.authMethod = "none";

        Mail::SmtpClient client(cfg);
        int caughtCode = 0;
        std::string caughtReply;
        bool threw = false;
        try {
            client.send(sampleMessage());
        } catch (const Mail::MailError& e) {
            threw = true;
            caughtCode = e.code();
            caughtReply = e.reply();
        }
        rejecting.join();

        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_EQ(caughtCode, 550);
        NOVA_CHECK_TRUE(caughtReply.find("no such user here") != std::string::npos);

        // RCPT ke baad DATA nahi gaya
        const std::vector<std::string> cmds = commandsSnapshot(rejecting);
        NOVA_CHECK_TRUE(hasCommand(cmds, "RCPT TO"));
        NOVA_CHECK_FALSE(hasCommand(cmds, "DATA"));
    }

    // connect fail (band port) -> MailError, code 0
    {
        FakeSmtp temp;
        int deadPort = 0;
        if (temp.start()) {
            deadPort = temp.port;
            temp.join();                 // listen socket band -> us port par koi nahi sun raha
        }
        NOVA_CHECK_TRUE(deadPort > 0);
        Mail::SmtpConfig cfg;
        cfg.host = "127.0.0.1";
        cfg.port = deadPort;
        cfg.timeoutSeconds = 2;
        Mail::SmtpClient client(cfg);
        bool threw = false;
        try {
            client.connect();
        } catch (const Mail::MailError& e) {
            threw = true;
            NOVA_CHECK_EQ(e.code(), 0);
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_FALSE(client.connected());
    }

    // TLS off build me STARTTLS saaf error deta hai
    {
        Mail::SmtpConfig cfg;
        cfg.startTls = true;
        Mail::SmtpClient client(cfg);
        bool threw = false;
        try {
            client.startTls();
        } catch (const Mail::MailError&) {
            threw = true;
        }
        NOVA_CHECK_TRUE(threw);
    }
}

// ============================================================
//  9. Notifications — mail + custom channel
// ============================================================
{
    auto log = std::make_shared<Mail::LogTransport>();
    auto mailChannel = std::make_shared<Notifications::MailChannel>(log);
    mailChannel->from("noreply@example.com");
    mailChannel->subjectTemplate("[Nova] {{ $notification }} — {{ $name }}");
    mailChannel->textTemplate("Namaste {{ $name }}, order #{{ $order }} ship ho gaya.");
    mailChannel->htmlTemplate("<p>Namaste {{ $name }}</p>");
    mailChannel->templateData(Json::object({{"brand", "Nova"}}));

    int callbackCalls = 0;
    std::string lastChannelName;
    auto smsChannel = std::make_shared<Notifications::CallbackChannel>(
        "sms", [&callbackCalls, &lastChannelName](const Notifications::Notification& n,
                                                  const Notifications::Notifiable& to) {
            ++callbackCalls;
            lastChannelName = n.name() + ":" + to.email;
            return Notifications::ChannelResult::success();
        });

    Notifications::NotificationManager manager;
    NOVA_CHECK_FALSE(manager.hasChannel("mail"));
    manager.addChannel(mailChannel);
    manager.addChannel(smsChannel);
    NOVA_CHECK_TRUE(manager.hasChannel("mail"));
    NOVA_CHECK_TRUE(manager.hasChannel("sms"));
    NOVA_CHECK_EQ(manager.channelCount(), static_cast<std::size_t>(2));
    NOVA_CHECK_TRUE(manager.channel("mail") != nullptr);
    NOVA_CHECK_TRUE(manager.channel("nope") == nullptr);

    Notifications::Notification notification("order.shipped");
    notification.via("mail").via("sms").with("order", 42).with("name", "Ravi");

    NOVA_CHECK_STR_EQ(notification.name(), "order.shipped");
    NOVA_CHECK_EQ(notification.channels().size(), static_cast<std::size_t>(2));
    NOVA_CHECK_TRUE(notification.data().contains("order"));

    const Notifications::DispatchResult result =
        manager.send(notification, Notifications::Notifiable("ravi@example.com", "Ravi", "u-1"));

    NOVA_CHECK_TRUE(result.ok());
    NOVA_CHECK_EQ(result.successCount(), static_cast<std::size_t>(2));
    NOVA_CHECK_EQ(result.failureCount(), static_cast<std::size_t>(0));
    NOVA_CHECK_EQ(result.outcomes().size(), static_cast<std::size_t>(2));
    NOVA_CHECK_TRUE(result.has("mail"));
    NOVA_CHECK_TRUE(result.has("sms"));
    NOVA_CHECK_TRUE(result.forChannel("mail").ok);
    NOVA_CHECK_STR_EQ(result.forChannel("mail").error, "");

    // mail channel ne template render karke bheja
    NOVA_CHECK_EQ(log->count(), static_cast<std::size_t>(1));
    const Message& sent = log->last();
    NOVA_CHECK_STR_EQ(sent.from, "noreply@example.com");
    NOVA_CHECK_EQ(sent.to.size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(sent.to[0], "ravi@example.com");
    NOVA_CHECK_STR_EQ(sent.subject, "[Nova] order.shipped — Ravi");
    NOVA_CHECK_STR_EQ(sent.text, "Namaste Ravi, order #42 ship ho gaya.");
    NOVA_CHECK_STR_EQ(sent.html, "<p>Namaste Ravi</p>");

    // custom channel chala
    NOVA_CHECK_EQ(callbackCalls, 1);
    NOVA_CHECK_STR_EQ(lastChannelName, "order.shipped:ravi@example.com");
    NOVA_CHECK_EQ(smsChannel->callCount(), static_cast<std::size_t>(1));

    // unknown channel -> failure, baaki channels phir bhi chalte hain
    Notifications::Notification unknown("ping");
    unknown.via("mail").via("pigeon");
    const Notifications::DispatchResult partial = manager.send(unknown, "ravi@example.com", "Ravi");
    NOVA_CHECK_FALSE(partial.ok());
    NOVA_CHECK_EQ(partial.successCount(), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(partial.failureCount(), static_cast<std::size_t>(1));
    NOVA_CHECK_FALSE(partial.forChannel("pigeon").ok);
    NOVA_CHECK_TRUE(partial.forChannel("pigeon").error.find("pigeon") != std::string::npos);
    NOVA_CHECK_EQ(log->count(), static_cast<std::size_t>(2));

    // via hi nahi diya -> fail
    Notifications::Notification empty("empty");
    const Notifications::DispatchResult none = manager.send(empty, "ravi@example.com");
    NOVA_CHECK_FALSE(none.ok());
    NOVA_CHECK_EQ(none.outcomes().size(), static_cast<std::size_t>(1));

    // email khali -> mail channel fail (crash nahi)
    Notifications::Notification noEmail("x");
    noEmail.via("mail");
    const Notifications::DispatchResult bad = manager.send(noEmail, Notifications::Notifiable());
    NOVA_CHECK_FALSE(bad.ok());
    NOVA_CHECK_TRUE(bad.forChannel("mail").error.find("email") != std::string::npos);

    // callback channel jo throw kare -> failure banti hai
    auto boom = std::make_shared<Notifications::CallbackChannel>(
        "boom", [](const Notifications::Notification&, const Notifications::Notifiable&) {
            return Notifications::ChannelResult::failure("sms gateway down");
        });
    manager.addChannel(boom);
    Notifications::Notification b("alert");
    b.via("boom");
    const Notifications::DispatchResult failed = manager.send(b, "ravi@example.com");
    NOVA_CHECK_FALSE(failed.ok());
    NOVA_CHECK_STR_EQ(failed.forChannel("boom").error, "sms gateway down");

    // transport fail -> mail channel failure
    auto broken = std::make_shared<Mail::SendmailTransport>();      // na dir na hook
    auto brokenChannel = std::make_shared<Notifications::MailChannel>(broken);
    manager.addChannel(brokenChannel);
    Notifications::Notification n2("x");
    n2.via("mail");
    const Notifications::DispatchResult brokenResult = manager.send(n2, "ravi@example.com");
    NOVA_CHECK_FALSE(brokenResult.ok());
    NOVA_CHECK_TRUE(brokenResult.forChannel("mail").error.size() > 0);

    // channel null -> error
    NOVA_CHECK_THROWS(manager.addChannel(nullptr));

    // default text body (koi template nahi)
    auto log2 = std::make_shared<Mail::LogTransport>();
    Notifications::NotificationManager simple;
    simple.addChannel(std::make_shared<Notifications::MailChannel>(log2));
    Notifications::Notification bare("plain.ping");
    bare.via("mail").with("k", "v");
    const Notifications::DispatchResult simpleResult = simple.send(bare, "ravi@example.com");
    NOVA_CHECK_TRUE(simpleResult.ok());
    NOVA_CHECK_STR_EQ(log2->last().subject, "plain.ping");
    NOVA_CHECK_TRUE(log2->last().text.find("plain.ping") != std::string::npos);

    // MailChannel bina transport -> failure
    Notifications::MailChannel orphan(nullptr);
    NOVA_CHECK_FALSE(orphan.send(bare, Notifications::Notifiable("a@b.com")).ok);
}

// ============================================================
//  10. End to end: notification -> mail channel -> SMTP -> fake server
// ============================================================
{
    FakeSmtp server;
    const bool ok = server.start();
    NOVA_CHECK_TRUE(ok);
    if (ok) {
        server.worker = std::thread([&server]() { server.handle(); });

        Mail::SmtpConfig cfg;
        cfg.host = "127.0.0.1";
        cfg.port = server.port;
        cfg.authMethod = "none";

        auto transport = std::make_shared<Mail::SmtpTransport>(cfg);
        NOVA_CHECK_STR_EQ(transport->name(), "smtp");

        Notifications::NotificationManager manager;
        auto mailChannel = std::make_shared<Notifications::MailChannel>(transport);
        mailChannel->from("noreply@example.com");
        mailChannel->subjectTemplate("Hello {{ $name }}");
        mailChannel->textTemplate("Body for {{ $name }}");
        manager.addChannel(mailChannel);

        Notifications::Notification n("welcome");
        n.via("mail").with("name", "Ravi");
        const Notifications::DispatchResult result = manager.send(n, "ravi@example.com", "Ravi");

        server.join();

        NOVA_CHECK_TRUE(result.ok());
        const std::string got = server.dataSnapshot();
        NOVA_CHECK_TRUE(got.find("Subject: Hello Ravi") != std::string::npos);
        NOVA_CHECK_TRUE(got.find("RCPT TO:<ravi@example.com>") == std::string::npos);   // command nahi, data me nahi
        NOVA_CHECK_TRUE(got.find("From: noreply@example.com") != std::string::npos);
        NOVA_CHECK_TRUE(got.find("Body for Ravi") != std::string::npos);
        NOVA_CHECK_TRUE(hasCommand(commandsSnapshot(server), "MAIL FROM:<noreply@example.com>"));
    }
}

NOVA_TEST_END()
