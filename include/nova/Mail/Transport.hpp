#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <nova/Mail/Message.hpp>
#include <nova/Mail/SmtpClient.hpp>

namespace nova {
namespace Mail {

// ============================================================
//  nova::Mail::Transport — "message kaise jaaye" ka interface
//
//  Usage:
//      auto log = std::make_shared<nova::Mail::LogTransport>();
//      log->send(message);                 // kahin nahi jaata, yaad rakhta hai
//      log->count();                       // kitne bheje
//      log->last().subject;                // aakhri message
//
//      nova::Mail::SmtpTransport smtp(cfg);   // asli SMTP
//      nova::Mail::SendmailTransport fallback(dir);  // .eml file likh do
// ============================================================
class Transport {
public:
    virtual ~Transport() = default;
    virtual void send(const Message& message) = 0;     // fail par MailError throw
    virtual std::string name() const = 0;
};

// ---- SMTP transport ----
class SmtpTransport : public Transport {
public:
    explicit SmtpTransport(const SmtpConfig& config) : config_(config) {}
    void send(const Message& message) override;
    std::string name() const override { return "smtp"; }
    const SmtpConfig& config() const { return config_; }

private:
    SmtpConfig config_;
};

// ---- log transport: bhejta nahi, sirf record karta hai (tests / dry-run) ----
class LogTransport : public Transport {
public:
    void send(const Message& message) override;
    std::string name() const override { return "log"; }

    const std::vector<Message>& messages() const { return messages_; }
    const Message& last() const;                 // khali ho to MailError
    std::size_t count() const { return messages_.size(); }
    void clear() { messages_.clear(); }

private:
    std::vector<Message> messages_;
};

// ---- sendmail fallback ----
//  Do tareeke:
//    1) directory di -> raw message "<directory>/<n>-<uuid>.eml" file me likha jata hai
//    2) hook diya  -> hook(rawMessage) bulaya jata hai (aap khud `sendmail -t` chalao)
class SendmailTransport : public Transport {
public:
    using Hook = std::function<void(const std::string& raw)>;

    explicit SendmailTransport(const std::string& directory = "", Hook hook = Hook());
    void send(const Message& message) override;
    std::string name() const override { return "sendmail"; }

    const std::vector<std::string>& writtenFiles() const { return files_; }
    const std::vector<std::string>& captured() const { return captured_; }
    void clear();

private:
    std::string directory_;
    Hook hook_;
    std::vector<std::string> files_;
    std::vector<std::string> captured_;
};

} // namespace Mail
} // namespace nova
