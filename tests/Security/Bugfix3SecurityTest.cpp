// ============================================================
//  nova — Security / Mail / Log / Http findings (batch 3) ke
//  regression checks. Sab offline (loopback / in-process only).
//
//   6  CORS allowLocalhost() — prefix match nahi, parsed host ka exact match
//   7  SMTP envelope address me CRLF -> command injection
//  12  Mail header name me CRLF/':' -> header injection
//  13  MemorySink data race (do thread ek hi logger par)
//  14  Multipart part-header terminator: jo pehle aaye wahi lo
//  16  HtmlSanitizer::allowUrlScheme("data") ka asar
//  17  sanitizer ka disallowed-content strip O(n) ho (pehle quadratic)
//  34  Request::parse() galat Content-Length par HttpError de
// ============================================================

#include <nova/Test.hpp>

#include <nova/Http/Multipart.hpp>
#include <nova/Http/Request.hpp>
#include <nova/Log.hpp>
#include <nova/Mail/Message.hpp>
#include <nova/Mail/SmtpClient.hpp>
#include <nova/Security/Cors.hpp>
#include <nova/Security/Sanitizer.hpp>

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#  include <winsock2.h>
#  include <ws2tcpip.h>
using TestSock = SOCKET;
static const TestSock kBadSock = INVALID_SOCKET;
static void testNetInit()
{
    static bool started = false;
    if (!started) {
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
        started = true;
    }
}
static void testNetClose(TestSock s) { ::closesocket(s); }
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <unistd.h>
using TestSock = int;
static const TestSock kBadSock = -1;
static void testNetInit() {}
static void testNetClose(TestSock s) { ::close(s); }
#endif

using namespace nova;
using namespace nova::Http;
using nova::Mail::Message;

namespace {

// chhota fake SMTP server — ek hi connection, 127.0.0.1 ka ephemeral port
struct FakeSmtp {
    TestSock listenFd = kBadSock;
    int port = 0;
    std::thread worker;
    std::mutex mutex;
    std::vector<std::string> commands;      // server ne jo command lines dekhi

    static bool sendLine(TestSock fd, const std::string& line)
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
        testNetInit();
        listenFd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (listenFd == kBadSock) return false;
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = ::htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;                                  // ephemeral port
        if (::bind(listenFd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) return false;
        if (::listen(listenFd, 1) != 0) return false;
        sockaddr_in bound{};
        socklen_t len = sizeof bound;
        if (::getsockname(listenFd, reinterpret_cast<sockaddr*>(&bound), &len) != 0) return false;
        port = static_cast<int>(::ntohs(bound.sin_port));
        return port > 0;
    }

    void handle()
    {
        const TestSock fd = ::accept(listenFd, nullptr, nullptr);
        if (fd == kBadSock) return;

        sendLine(fd, "220 fake.nova.test ESMTP ready");
        std::string buffer;
        bool inData = false;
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
                        dataBlock.clear();
                        sendLine(fd, "250 2.0.0 queued as FAKE123");
                    } else {
                        dataBlock += line + "\r\n";
                    }
                    continue;
                }

                {
                    std::lock_guard<std::mutex> lock(mutex);
                    commands.push_back(line);
                }

                std::string upper = line;
                for (char& c : upper) {
                    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
                }

                if (upper.rfind("EHLO", 0) == 0 || upper.rfind("HELO", 0) == 0) {
                    sendLine(fd, "250-fake.nova.test");
                    sendLine(fd, "250 OK");
                } else if (upper.rfind("MAIL FROM", 0) == 0) {
                    sendLine(fd, "250 2.1.0 sender ok");
                } else if (upper.rfind("RCPT TO", 0) == 0) {
                    sendLine(fd, "250 2.1.5 recipient ok");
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
        testNetClose(fd);
    }

    void join()
    {
        if (worker.joinable()) worker.join();
        if (listenFd != kBadSock) {
            testNetClose(listenFd);
            listenFd = kBadSock;
        }
    }

    bool sawCommand(const std::string& needle) const
    {
        std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(mutex));
        for (const auto& c : commands) {
            if (c.find(needle) != std::string::npos) return true;
        }
        return false;
    }
};

} // namespace

NOVA_TEST_MAIN("Bugfix3SecurityTest")
{
    // ------------------------------------------------------------
    //  6. CORS allowLocalhost() — exact host match
    // ------------------------------------------------------------
    {
        Cors local;
        local.allowLocalhost(true);

        // asli localhost origins allowed
        NOVA_CHECK_TRUE(local.originAllowed("http://localhost:5173"));
        NOVA_CHECK_TRUE(local.originAllowed("http://localhost"));
        NOVA_CHECK_TRUE(local.originAllowed("https://localhost:8443"));
        NOVA_CHECK_TRUE(local.originAllowed("http://127.0.0.1:3000"));
        NOVA_CHECK_STR_EQ(local.resolveOrigin("http://localhost:5173"), "http://localhost:5173");

        // prefix-match bypass band: host poora match hona chahiye
        NOVA_CHECK_FALSE(local.originAllowed("http://localhost.evil.com"));
        NOVA_CHECK_FALSE(local.originAllowed("https://localhost.attacker.test"));
        NOVA_CHECK_FALSE(local.originAllowed("http://127.0.0.1.evil.com"));
        NOVA_CHECK_FALSE(local.originAllowed("http://localhost-evil.com"));
        NOVA_CHECK_FALSE(local.originAllowed("http://localhost@evil.com"));
        NOVA_CHECK_FALSE(local.originAllowed("http://evil.com/localhost"));
        NOVA_CHECK_TRUE(local.resolveOrigin("http://localhost.evil.com").empty());

        // credentials ke saath bhi echo nahi hota
        Cors cred;
        cred.allowLocalhost(true).allowCredentials(true);
        NOVA_CHECK_TRUE(cred.resolveOrigin("http://localhost.evil.com").empty());
        NOVA_CHECK_STR_EQ(cred.resolveOrigin("http://localhost:5173"), "http://localhost:5173");

        // doosra scheme (file:, ws:) localhost par allow nahi
        NOVA_CHECK_FALSE(local.originAllowed("ftp://localhost"));
    }

    // ------------------------------------------------------------
    //  7. SMTP envelope address — CRLF injection
    // ------------------------------------------------------------
    {
        // setters galat address reject karte hain (MailError)
        NOVA_CHECK_THROWS(Message().setFrom("a@b.com\r\nRCPT TO:<attacker@evil.com>"));
        NOVA_CHECK_THROWS(Message().addTo("a@b.com\r\nRCPT TO:<attacker@evil.com>"));
        NOVA_CHECK_THROWS(Message().addCc("a@b.com\nDATA"));
        NOVA_CHECK_THROWS(Message().addBcc("attacker@evil.com>"));
        NOVA_CHECK_THROWS(Message().setReplyTo("no-at-sign"));
        NOVA_CHECK_THROWS(Message().setFrom("a@b@c.com"));
        NOVA_CHECK_THROWS(Message().setFrom("@b.com"));
        NOVA_CHECK_THROWS(Message().setFrom("a@"));

        // valid forms chalte rehte hain (display-name form bhi)
        NOVA_CHECK_NO_THROW(Message().setFrom("alice@example.com"));
        NOVA_CHECK_NO_THROW(Message().addTo("Alice <alice@example.com>"));
        NOVA_CHECK_NO_THROW(Message().addCc("bob@example.com"));
        Message ok;
        ok.setFrom("nova@example.com").addTo("Alice <alice@example.com>");
        ok.subject = "hi";
        ok.text = "body";
        NOVA_CHECK_TRUE(ok.toRaw().find("Alice <alice@example.com>") != std::string::npos);

        // client bhi guard karta hai — direct field assignment se aaya kharab
        // address bhejne se pehle hi reject ho jata hai
        FakeSmtp server;
        const bool listening = server.start();
        NOVA_CHECK_TRUE(listening);
        if (listening) {
            server.worker = std::thread([&server]() { server.handle(); });

            Message evil;
            evil.from = "nova@example.com";
            evil.to.push_back("ravi@example.com\r\nRCPT TO:<attacker@evil.com>");
            evil.subject = "inject";
            evil.text = "hello";

            Mail::SmtpConfig cfg;
            cfg.host = "127.0.0.1";
            cfg.port = server.port;
            cfg.authMethod = "none";
            cfg.timeoutSeconds = 10;

            Mail::SmtpClient client(cfg);
            bool threw = false;
            std::string what;
            try {
                client.send(evil);
            } catch (const Mail::MailError& e) {
                threw = true;
                what = e.what();
            }
            server.join();

            NOVA_CHECK_TRUE(threw);
            NOVA_CHECK_TRUE(what.find("galat") != std::string::npos);
            NOVA_CHECK_FALSE(client.connected());
            // attacker ka RCPT server tak pahucha hi nahi
            NOVA_CHECK_FALSE(server.sawCommand("attacker@evil.com"));
            NOVA_CHECK_FALSE(server.sawCommand("DATA"));
            NOVA_CHECK_TRUE(server.sawCommand("MAIL FROM:<nova@example.com>"));
        }

        // valid message (display-name wala from) normally chala jata hai aur
        // envelope me sirf address jata hai
        FakeSmtp good;
        const bool okStart = good.start();
        NOVA_CHECK_TRUE(okStart);
        if (okStart) {
            good.worker = std::thread([&good]() { good.handle(); });

            Message msg;
            msg.from = "Alice <alice@example.com>";
            msg.to.push_back("ravi@example.com");
            msg.subject = "ok";
            msg.text = "hello";

            Mail::SmtpConfig cfg;
            cfg.host = "127.0.0.1";
            cfg.port = good.port;
            cfg.authMethod = "none";
            cfg.timeoutSeconds = 10;

            Mail::SmtpClient client(cfg);
            client.send(msg);
            good.join();

            NOVA_CHECK_TRUE(good.sawCommand("MAIL FROM:<alice@example.com>"));
            NOVA_CHECK_TRUE(good.sawCommand("RCPT TO:<ravi@example.com>"));
            NOVA_CHECK_TRUE(good.sawCommand("DATA"));
        }

        // seedha mailFrom()/rcptTo() par bhi wahi guard
        {
            Mail::SmtpClient client("127.0.0.1", 1);
            NOVA_CHECK_THROWS(client.mailFrom("a@b.com\r\nRCPT TO:<attacker@evil.com>"));
            NOVA_CHECK_THROWS(client.rcptTo("attacker@evil.com>"));
            NOVA_CHECK_THROWS(client.rcptTo("<no-at-sign>"));
        }
    }

    // ------------------------------------------------------------
    //  12. Mail header-name injection
    // ------------------------------------------------------------
    {
        Message msg;
        msg.from = "nova@example.com";
        msg.to.push_back("ravi@example.com");
        msg.subject = "hello";
        msg.text = "body";

        // naam me CR/LF/':' -> reject
        NOVA_CHECK_THROWS(msg.addHeader("X-Tag\r\nBcc: attacker@evil.com", "v"));
        NOVA_CHECK_THROWS(msg.addHeader("X-Tag\nBcc: attacker@evil.com", "v"));
        NOVA_CHECK_THROWS(msg.addHeader("X-Tag: extra", "v"));
        NOVA_CHECK_THROWS(msg.addHeader("", "v"));
        NOVA_CHECK_THROWS(msg.addHeader("X Bad", "v"));

        // normal naam chalta hai
        NOVA_CHECK_NO_THROW(msg.addHeader("X-Custom", "value-1"));
        const std::string raw = msg.toRaw();
        NOVA_CHECK_TRUE(raw.find("X-Custom: value-1\r\n") != std::string::npos);
        NOVA_CHECK_TRUE(raw.find("Bcc:") == std::string::npos);

        // extraHeaders public hai — direct push_back se aaya kharab naam bhi
        // output me nahi jata
        msg.extraHeaders.emplace_back("X-Evil\r\nBcc: attacker@evil.com", "v");
        const std::string raw2 = msg.toRaw();
        NOVA_CHECK_TRUE(raw2.find("attacker@evil.com") == std::string::npos);
        NOVA_CHECK_TRUE(raw2.find("Bcc:") == std::string::npos);
        NOVA_CHECK_TRUE(raw2.find("X-Custom: value-1") != std::string::npos);
    }

    // ------------------------------------------------------------
    //  13. MemorySink thread safety
    // ------------------------------------------------------------
    {
        auto sink = std::make_shared<MemorySink>();
        Logger logger("bugfix3-race");
        logger.setLevel(LogLevel::Info);
        logger.addSink(sink);

        const int kThreads = 4;
        const int kPerThread = 250;
        std::atomic<int> started{0};
        std::vector<std::thread> writers;
        writers.reserve(static_cast<std::size_t>(kThreads));
        for (int t = 0; t < kThreads; ++t) {
            writers.emplace_back([&logger, &started, t, kPerThread]() {
                ++started;
                for (int i = 0; i < kPerThread; ++i) {
                    logger.info("line " + std::to_string(t) + "-" + std::to_string(i));
                }
            });
        }

        // saath hi ek reader — lines()/last()/join()/count() lock ke andar hi
        // padhte hain (pehle unlocked the)
        std::thread reader([&sink, &started, kThreads]() {
            while (started.load() < kThreads) {
                (void)sink->count();
            }
            for (int i = 0; i < 200; ++i) {
                const std::vector<std::string> snap = sink->lines();
                (void)snap;
                (void)sink->last();
                (void)sink->join("|");
            }
        });

        for (auto& w : writers) w.join();
        reader.join();

        const std::size_t expected = static_cast<std::size_t>(kThreads * kPerThread);
        NOVA_CHECK_EQ(sink->count(), expected);
        NOVA_CHECK_EQ(sink->lines().size(), expected);
        NOVA_CHECK_TRUE(sink->last().find("line ") != std::string::npos);
        NOVA_CHECK_TRUE(sink->join("\n").size() > expected);
        sink->clear();
        NOVA_CHECK_EQ(sink->count(), static_cast<std::size_t>(0));
    }

    // ------------------------------------------------------------
    //  14. Multipart — LF headers + binary content me \r\n\r\n
    // ------------------------------------------------------------
    {
        const std::string boundary = "XBOUND";
        const std::string contentType = "multipart/form-data; boundary=" + boundary;
        const std::string payload = std::string("PRE\r\n\r\nPOST\x00\x01\x02", 14);

        // part ke headers LF-terminated hain, content me \r\n\r\n hai
        std::string body;
        body += "--" + boundary + "\n";
        body += "Content-Disposition: form-data; name=\"f\"; filename=\"a.bin\"\n";
        body += "Content-Type: application/octet-stream\n";
        body += "\n";
        body += payload;
        body += "\n--" + boundary + "--\n";

        MultipartForm form;
        std::string error;
        NOVA_CHECK_TRUE(MultipartForm::parse(body, contentType, form, &error));
        NOVA_CHECK_EQ(form.fileCount(), static_cast<std::size_t>(1));
        const UploadedFile* file = form.file("f");
        NOVA_CHECK_TRUE(file != nullptr);
        if (file != nullptr) {
            NOVA_CHECK_STR_EQ(file->filename, "a.bin");
            NOVA_CHECK_STR_EQ(file->contentType, "application/octet-stream");
            // payload poora aana chahiye (pehle headerEnd content ke andar chala jata tha)
            NOVA_CHECK_STR_EQ(file->data, payload);
        }

        // CRLF wala normal case bhi waisa hi chale
        std::string crlfBody;
        crlfBody += "--" + boundary + "\r\n";
        crlfBody += "Content-Disposition: form-data; name=\"f\"; filename=\"a.bin\"\r\n";
        crlfBody += "Content-Type: application/octet-stream\r\n";
        crlfBody += "\r\n";
        crlfBody += payload;
        crlfBody += "\r\n--" + boundary + "--\r\n";

        MultipartForm crlfForm;
        NOVA_CHECK_TRUE(MultipartForm::parse(crlfBody, contentType, crlfForm, &error));
        const UploadedFile* crlfFile = crlfForm.file("f");
        NOVA_CHECK_TRUE(crlfFile != nullptr);
        if (crlfFile != nullptr) {
            NOVA_CHECK_STR_EQ(crlfFile->data, payload);
        }
    }

    // ------------------------------------------------------------
    //  16. HtmlSanitizer::allowUrlScheme("data")
    // ------------------------------------------------------------
    {
        const std::string html = "<img src=\"data:image/png;base64,AAAA\" alt=\"x\">";

        HtmlSanitizer strict;
        NOVA_CHECK_FALSE(strict.urlAllowed("data:image/png;base64,AAAA"));
        const std::string strictOut = strict.sanitize(html);
        NOVA_CHECK_TRUE(strictOut.find("data:image") == std::string::npos);
        NOVA_CHECK_TRUE(strictOut.find("alt=\"x\"") != std::string::npos);

        // escape hatch: scheme allow karo -> ab data: URL bachta hai
        HtmlSanitizer relaxed;
        relaxed.allowUrlScheme("data");
        NOVA_CHECK_TRUE(relaxed.urlAllowed("data:image/png;base64,AAAA"));
        const std::string relaxedOut = relaxed.sanitize(html);
        NOVA_CHECK_TRUE(relaxedOut.find("data:image/png;base64,AAAA") != std::string::npos);
        NOVA_CHECK_TRUE(relaxedOut.find("alt=\"x\"") != std::string::npos);

        // allow karte hue bhi javascript: nahi jaata
        NOVA_CHECK_TRUE(relaxed.sanitize("<a href=\"javascript:alert(1)\">x</a>").find("javascript:")
                        == std::string::npos);
    }

    // ------------------------------------------------------------
    //  17. sanitizer ka disallowed-content stripper linear ho
    // ------------------------------------------------------------
    {
        HtmlSanitizer s;

        // "</scriptx" par match nahi hona chahiye, asli "</script>" par ho
        const std::string tricky = "<script>a</scriptx>b</script>after";
        NOVA_CHECK_STR_EQ(s.sanitize(tricky), "after");

        // bahut saare "almost" matches — pehle har iteration me lowercase(html)
        // dobara banti thi (quadratic). Ab ek hi baar.
        std::string many = "<script>";
        for (int i = 0; i < 20000; ++i) many += "</scriptx";
        many += "</script>tail";

        const auto start = std::chrono::steady_clock::now();
        const std::string out = s.sanitize(many);
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();

        NOVA_CHECK_STR_EQ(out, "tail");
        NOVA_CHECK_MSG(elapsed < 3000, "sanitizer bahut slow hai (quadratic scan wapas?)");
    }

    // ------------------------------------------------------------
    //  34. Request::parse() galat Content-Length par HttpError
    // ------------------------------------------------------------
    {
        // non-digit -> throw (pehle chup-chaap poora buffer body ban jata tha)
        NOVA_CHECK_THROWS(Request::parse(
            "POST / HTTP/1.1\r\nHost: x\r\nContent-Length: abc\r\n\r\nhello"));
        NOVA_CHECK_THROWS(Request::parse(
            "POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 5, 5\r\n\r\nhello"));
        NOVA_CHECK_THROWS(Request::parse(
            "POST / HTTP/1.1\r\nHost: x\r\nContent-Length: -1\r\n\r\nhello"));
        NOVA_CHECK_THROWS(Request::parse(
            "POST / HTTP/1.1\r\nHost: x\r\nContent-Length: \r\n\r\nhello"));
        NOVA_CHECK_FALSE(Request::isValid(
            "POST / HTTP/1.1\r\nHost: x\r\nContent-Length: abc\r\n\r\nhello"));

        // valid Content-Length pehle jaisa hi clamp karta hai
        const Request ok = Request::parse(
            "POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 5\r\n\r\nhelloEXTRA");
        NOVA_CHECK_STR_EQ(ok.body(), "hello");

        // Content-Length hi na ho -> bina error ke baaki buffer body
        const Request noCl = Request::parse("POST / HTTP/1.1\r\nHost: x\r\n\r\nhello");
        NOVA_CHECK_STR_EQ(noCl.body(), "hello");

        // Content-Length: 0 -> khali body
        const Request zero = Request::parse("POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 0\r\n\r\n");
        NOVA_CHECK_TRUE(zero.body().empty());
    }
}

NOVA_TEST_END();
