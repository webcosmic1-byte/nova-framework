// ============================================================
//  nova::Mail::SmtpClient — plain TCP SMTP dialogue
//  (greeting -> EHLO -> AUTH LOGIN/PLAIN -> MAIL FROM -> RCPT TO ->
//   DATA -> QUIT; har fail par MailError + server ka reply)
// ============================================================

#include <nova/Mail/SmtpClient.hpp>

#include <nova/Encoding/Base64.hpp>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <sstream>

#if defined(_WIN32)
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <netdb.h>
#  include <netinet/in.h>
#  include <netinet/tcp.h>
#  include <sys/socket.h>
#  include <sys/time.h>
#  include <sys/types.h>
#  include <unistd.h>
#endif

namespace nova {
namespace Mail {

namespace {

#if defined(_WIN32)
using SocketHandle = SOCKET;
const SocketHandle kInvalidSocket = INVALID_SOCKET;

void ensureWinsock()
{
    static bool started = false;
    if (!started) {
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
        started = true;
    }
}

void closeSocket(SocketHandle fd) { ::closesocket(fd); }

bool setTimeouts(SocketHandle fd, int seconds)
{
    DWORD ms = static_cast<DWORD>(seconds * 1000);
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof ms);
    return true;
}

int sendFlags() { return 0; }
int lastSocketError() { return ::WSAGetLastError(); }
#else
using SocketHandle = int;
const SocketHandle kInvalidSocket = -1;

void ensureWinsock() {}

void closeSocket(SocketHandle fd) { ::close(fd); }

bool setTimeouts(SocketHandle fd, int seconds)
{
    timeval tv{};
    tv.tv_sec = seconds;
    tv.tv_usec = 0;
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    return true;
}

int sendFlags() { return MSG_NOSIGNAL; }
int lastSocketError() { return errno; }
#endif

std::string errorText(int code)
{
    return "socket error " + std::to_string(code);
}

// Envelope address: sirf plain "local@domain" chahiye.
// "Alice <alice@example.com>" ho to angle brackets ke andar wala hissa lo.
// CR/LF/control char ya doosra '<' / '>' ho to reject — warna
// "a@b.com\r\nRCPT TO:<attacker@evil.com>" extra recipient jod deta tha.
bool envelopeAddress(const std::string& input, std::string& out)
{
    out.clear();
    if (input.empty()) return false;
    for (char c : input) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7f) return false;      // CR / LF / control chars
    }

    std::string addr = input;
    const std::size_t lt = input.find('<');
    if (lt != std::string::npos) {
        const std::size_t gt = input.find('>', lt + 1);
        if (gt == std::string::npos) return false;
        if (input.find('<', lt + 1) != std::string::npos) return false;
        if (input.find('>', gt + 1) != std::string::npos) return false;
        addr = input.substr(lt + 1, gt - lt - 1);
    } else if (input.find('>') != std::string::npos) {
        return false;
    }

    const std::size_t first = addr.find_first_not_of(" \t");
    if (first == std::string::npos) return false;
    const std::size_t last = addr.find_last_not_of(" \t");
    addr = addr.substr(first, last - first + 1);
    if (addr.empty()) return false;
    if (addr.find(' ') != std::string::npos || addr.find('\t') != std::string::npos) return false;

    const std::size_t at = addr.find('@');
    if (at == std::string::npos || at == 0 || at + 1 >= addr.size()) return false;
    if (addr.find('@', at + 1) != std::string::npos) return false;   // sirf ek '@'

    out = addr;
    return true;
}

} // namespace

SmtpClient::SmtpClient(const SmtpConfig& config) : config_(config) {}

SmtpClient::SmtpClient(const std::string& host, int port) : config_()
{
    config_.host = host;
    config_.port = port;
}

SmtpClient::~SmtpClient()
{
    close();
}

// ---- socket plumbing ----

void SmtpClient::note(const std::string& line)
{
    transcript_.push_back(line);
}

bool SmtpClient::writeRaw(const std::string& data)
{
    if (fd_ < 0) return false;
    std::size_t sent = 0;
    while (sent < data.size()) {
        const int n = static_cast<int>(::send(static_cast<SocketHandle>(fd_), data.data() + sent,
                                              static_cast<int>(data.size() - sent), sendFlags()));
        if (n <= 0) return false;
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

bool SmtpClient::writeLine(const std::string& line)
{
    note("C: " + line);
    return writeRaw(line + "\r\n");
}

// server ka reply padho: "250-..." lines chalti rehti hain jab tak "250 " na mile
bool SmtpClient::readReply(int& code, std::string& reply)
{
    code = 0;
    reply.clear();
    if (fd_ < 0) return false;

    for (;;) {
        const std::size_t nl = buffer_.find("\r\n");
        if (nl != std::string::npos) {
            const std::string line = buffer_.substr(0, nl);
            buffer_.erase(0, nl + 2);
            note("S: " + line);

            if (line.size() >= 3) {
                bool digits = true;
                for (int i = 0; i < 3; ++i) {
                    if (line[static_cast<std::size_t>(i)] < '0' || line[static_cast<std::size_t>(i)] > '9') {
                        digits = false;
                    }
                }
                if (digits) {
                    const int parsed = (line[0] - '0') * 100 + (line[1] - '0') * 10 + (line[2] - '0');
                    code = parsed;
                    if (line.size() == 3 || line[3] != '-') {
                        if (!reply.empty()) reply += "\n";
                        reply += line.substr(4);
                        lastCode_ = code;
                        lastReply_ = reply;
                        return true;
                    }
                    if (!reply.empty()) reply += "\n";
                    reply += line.size() > 4 ? line.substr(4) : "";
                    continue;
                }
            }
            if (!reply.empty()) reply += "\n";
            reply += line;
            continue;
        }

        char chunk[1024];
        const int n = static_cast<int>(::recv(static_cast<SocketHandle>(fd_), chunk, sizeof chunk, 0));
        if (n <= 0) {
            if (!buffer_.empty()) {
                // aakhri line bina CRLF aayi ho
                note("S: " + buffer_);
                const std::string line = buffer_;
                buffer_.clear();
                if (line.size() >= 3) {
                    code = (line[0] - '0') * 100 + (line[1] - '0') * 10 + (line[2] - '0');
                    reply = line.size() > 4 ? line.substr(4) : "";
                    lastCode_ = code;
                    lastReply_ = reply;
                    return true;
                }
            }
            return false;
        }
        buffer_.append(chunk, static_cast<std::size_t>(n));
    }
}

void SmtpClient::expect(int wantedClass, const std::string& step)
{
    int code = 0;
    std::string reply;
    if (!readReply(code, reply)) {
        throw MailError("smtp: " + step + " ka reply nahi mila (connection band?)", 0, reply);
    }
    const bool okClass = (wantedClass == 0) ? (code / 100 == 2 || code / 100 == 3) : (code / 100 == wantedClass);
    if (!okClass) {
        throw MailError("smtp: " + step + " fail hua: " + std::to_string(code) + " " + reply, code, reply);
    }
}

// ---- dialogue ----

void SmtpClient::connect()
{
    close();
    ensureWinsock();

    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    addrinfo* result = nullptr;
    const std::string portText = std::to_string(config_.port);
    const int rc = ::getaddrinfo(config_.host.c_str(), portText.c_str(), &hints, &result);
    if (rc != 0 || result == nullptr) {
        throw MailError("smtp: host resolve nahi hua: " + config_.host, 0, "");
    }

    SocketHandle fd = kInvalidSocket;
    for (addrinfo* it = result; it != nullptr; it = it->ai_next) {
        fd = ::socket(it->ai_family, it->ai_socktype, it->ai_protocol);
        if (fd == kInvalidSocket) continue;
        if (::connect(fd, it->ai_addr, static_cast<int>(it->ai_addrlen)) == 0) break;
        closeSocket(fd);
        fd = kInvalidSocket;
    }
    ::freeaddrinfo(result);

    if (fd == kInvalidSocket) {
        throw MailError("smtp: connect fail hua " + config_.host + ":" + portText, 0,
                        errorText(lastSocketError()));
    }
    fd_ = static_cast<long long>(fd);
    setTimeouts(fd, config_.timeoutSeconds > 0 ? config_.timeoutSeconds : 10);
    buffer_.clear();
    transcript_.clear();

    int code = 0;
    std::string reply;
    if (!readReply(code, reply)) {
        close();
        throw MailError("smtp: server ka greeting nahi aaya", 0, reply);
    }
    if (code != 220) {
        close();
        throw MailError("smtp: server ne greeting refuse kar di: " + std::to_string(code) + " " + reply,
                        code, reply);
    }
}

void SmtpClient::ehlo()
{
    if (!writeLine("EHLO " + config_.heloName)) {
        throw MailError("smtp: EHLO bhej nahi paye", 0, "");
    }
    expect(2, "EHLO");
}

void SmtpClient::startTls()
{
#if defined(NOVA_HAS_TLS)
    if (!writeLine("STARTTLS")) throw MailError("smtp: STARTTLS bhej nahi paye", 0, "");
    expect(2, "STARTTLS");
    throw MailError("smtp: STARTTLS handshake is build me implement nahi hai", 0, "");
#else
    throw MailError("smtp: STARTTLS ke liye Nova TLS ke saath build hona chahiye (NOVA_HAS_TLS)", 0, "");
#endif
}

void SmtpClient::authLogin()
{
    if (!writeLine("AUTH LOGIN")) throw MailError("smtp: AUTH LOGIN bhej nahi paye", 0, "");
    expect(0, "AUTH LOGIN");
    if (!writeLine(Base64::encode(config_.username))) throw MailError("smtp: username bhej nahi paye", 0, "");
    expect(0, "AUTH LOGIN username");
    if (!writeLine(Base64::encode(config_.password))) throw MailError("smtp: password bhej nahi paye", 0, "");
    expect(0, "AUTH LOGIN password");
}

void SmtpClient::authPlain()
{
    std::string blob;
    blob += '\0';
    blob += config_.username;
    blob += '\0';
    blob += config_.password;
    if (!writeLine("AUTH PLAIN " + Base64::encode(blob))) {
        throw MailError("smtp: AUTH PLAIN bhej nahi paye", 0, "");
    }
    expect(2, "AUTH PLAIN");
}

void SmtpClient::authenticate()
{
    if (config_.username.empty() || config_.authMethod == "none") return;
    if (config_.authMethod == "login") {
        authLogin();
    } else if (config_.authMethod == "plain") {
        authPlain();
    } else {
        // auto: pehle LOGIN, fail hone par PLAIN
        try {
            authLogin();
        } catch (const MailError&) {
            authPlain();
        }
    }
}

void SmtpClient::mailFrom(const std::string& address)
{
    std::string target;
    if (!envelopeAddress(address, target)) {
        throw MailError("smtp: galat MAIL FROM address: " + address, 0, "");
    }
    if (!writeLine("MAIL FROM:<" + target + ">")) {
        throw MailError("smtp: MAIL FROM bhej nahi paye", 0, "");
    }
    expect(2, "MAIL FROM");
}

void SmtpClient::rcptTo(const std::string& address)
{
    std::string target;
    if (!envelopeAddress(address, target)) {
        throw MailError("smtp: galat RCPT TO address: " + address, 0, "");
    }
    if (!writeLine("RCPT TO:<" + target + ">")) {
        throw MailError("smtp: RCPT TO bhej nahi paye", 0, "");
    }
    expect(2, "RCPT TO");
}

void SmtpClient::data(const std::string& raw)
{
    if (!writeLine("DATA")) throw MailError("smtp: DATA bhej nahi paye", 0, "");
    expect(3, "DATA");

    // dot-stuffing: '.' se shuru hone wali line ke aage ek '.' aur, phir ".\r\n" se end
    std::string payload;
    payload.reserve(raw.size() + 64);
    std::size_t start = 0;
    while (start < raw.size()) {
        const std::size_t nl = raw.find("\r\n", start);
        const bool last = (nl == std::string::npos);
        const std::string line = raw.substr(start, last ? std::string::npos : nl - start);
        if (!line.empty() && line[0] == '.') payload += '.';
        payload += line;
        payload += "\r\n";
        if (last) break;
        start = nl + 2;
    }
    payload += ".\r\n";

    note("C: <DATA " + std::to_string(raw.size()) + " bytes>");
    if (!writeRaw(payload)) throw MailError("smtp: message body bhej nahi paye", 0, "");
    expect(2, "DATA body");
}

void SmtpClient::quit()
{
    if (fd_ < 0) return;
    if (writeLine("QUIT")) {
        int code = 0;
        std::string reply;
        readReply(code, reply);      // 221 aaye ya na aaye, baad me socket band
    }
    close();
}

void SmtpClient::close()
{
    if (fd_ >= 0) {
        closeSocket(static_cast<SocketHandle>(fd_));
        fd_ = -1;
    }
    buffer_.clear();
}

void SmtpClient::send(const Message& message)
{
    const std::vector<std::string> targets = message.recipients();
    if (targets.empty()) throw MailError("smtp: message me koi recipient nahi", 0, "");
    const std::string sender = message.from.empty() ? config_.from : message.from;
    if (sender.empty()) throw MailError("smtp: message me 'from' nahi hai", 0, "");

    try {
        connect();
        ehlo();
        if (config_.startTls) startTls();
        authenticate();
        mailFrom(sender);
        for (const auto& target : targets) rcptTo(target);
        data(message.toRaw(false));      // Bcc header message me nahi jaata
        quit();
    } catch (...) {
        close();                          // fail par socket band — server ka wait khatam
        throw;
    }
}

} // namespace Mail
} // namespace nova
