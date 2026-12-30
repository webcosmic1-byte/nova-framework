#pragma once

#include <string>
#include <vector>

#include <nova/Mail/Message.hpp>

namespace nova {
namespace Mail {

// ============================================================
//  nova::Mail::SmtpClient — chhota SMTP client (plain TCP)
//
//  Usage:
//      nova::Mail::SmtpConfig cfg;
//      cfg.host = "127.0.0.1"; cfg.port = 2525;
//      cfg.username = "user"; cfg.password = "secret";   // AUTH LOGIN / PLAIN
//
//      nova::Mail::SmtpClient client(cfg);
//      client.send(message);            // connect + EHLO + AUTH + MAIL FROM +
//                                       // RCPT TO + DATA + QUIT ek hi call me
//
//  Har step fail hone par nova::Mail::MailError throw hota hai, jisme server
//  ka code (e.code()) aur poora reply (e.reply()) hota hai.
//  STARTTLS sirf tab available hai jab Nova TLS ke saath bana ho (NOVA_HAS_TLS).
// ============================================================
struct SmtpConfig {
    std::string host = "127.0.0.1";
    int port = 25;
    std::string username;
    std::string password;
    std::string authMethod = "auto";     // auto | login | plain | none
    int timeoutSeconds = 10;             // socket read/write timeout
    std::string heloName = "localhost";  // EHLO me bhejne wala naam
    std::string from;                    // optional default envelope sender
    bool startTls = false;               // true -> STARTTLS (TLS off build me error)
};

class SmtpClient {
public:
    explicit SmtpClient(const SmtpConfig& config = SmtpConfig());
    SmtpClient(const std::string& host, int port);
    ~SmtpClient();

    SmtpClient(const SmtpClient&) = delete;
    SmtpClient& operator=(const SmtpClient&) = delete;

    const SmtpConfig& config() const { return config_; }
    SmtpConfig& config() { return config_; }

    // ---- low-level dialogue (sab throw karte hain) ----
    void connect();                              // TCP connect + 220 greeting padho
    void ehlo();                                 // EHLO <heloName>
    void startTls();                             // STARTTLS (NOVA_HAS_TLS ke bina MailError)
    void authLogin();                            // AUTH LOGIN (base64 user/pass)
    void authPlain();                            // AUTH PLAIN <base64(\0user\0pass)>
    void authenticate();                         // config ke hisaab se login/plain
    void mailFrom(const std::string& address);   // MAIL FROM:<address>
    void rcptTo(const std::string& address);     // RCPT TO:<address>
    void data(const std::string& raw);           // DATA ... "." (dot-stuffing ke saath)
    void quit();                                 // QUIT
    void close();                                // socket band (chup-chaap)

    bool connected() const { return fd_ >= 0; }

    // ---- one shot ----
    void send(const Message& message);           // poori dialogue + QUIT

    // ---- debug / test ke liye ----
    const std::vector<std::string>& transcript() const { return transcript_; }
    int lastCode() const { return lastCode_; }
    const std::string& lastReply() const { return lastReply_; }

private:
    bool writeRaw(const std::string& data);
    bool writeLine(const std::string& line);
    bool readReply(int& code, std::string& reply);
    void expect(int wantedClass, const std::string& step);  // 2/3 = wahi class chahiye, 0 = 2xx ya 3xx
    void note(const std::string& line);

    SmtpConfig config_;
    long long fd_ = -1;
    std::string buffer_;
    std::vector<std::string> transcript_;
    int lastCode_ = 0;
    std::string lastReply_;
};

} // namespace Mail
} // namespace nova
