// ============================================================
//  nova::Mail transports — smtp / log / sendmail fallback
// ============================================================

#include <nova/Mail/Transport.hpp>

#include <nova/File/File.hpp>
#include <nova/File/Directory.hpp>
#include <nova/Uuid.hpp>

#include <fstream>
#include <string>

namespace nova {
namespace Mail {

// ---- SmtpTransport ----

void SmtpTransport::send(const Message& message)
{
    SmtpClient client(config_);
    client.send(message);
}

// ---- LogTransport ----

void LogTransport::send(const Message& message)
{
    messages_.push_back(message);
}

const Message& LogTransport::last() const
{
    if (messages_.empty()) throw MailError("log transport: abhi tak koi message nahi");
    return messages_.back();
}

// ---- SendmailTransport ----

SendmailTransport::SendmailTransport(const std::string& directory, Hook hook)
    : directory_(directory), hook_(std::move(hook))
{
}

void SendmailTransport::send(const Message& message)
{
    const std::string raw = message.toRaw();

    if (!directory_.empty()) {
        if (!Directory(directory_).exists()) {
            Directory(directory_).createAll();      // folder na ho to bana do
        }
        const std::string path = directory_ + "/" + Uuid::v4().toString() + ".eml";
        std::ofstream out(path, std::ios::binary);
        if (!out) throw MailError("sendmail transport: file nahi likh paye: " + path);
        out << raw;
        out.close();
        files_.push_back(path);
    }
    if (hook_) {
        captured_.push_back(raw);
        hook_(raw);
    }
    if (directory_.empty() && !hook_) {
        throw MailError("sendmail transport: na directory di na hook — kuch bhej nahi sakte");
    }
}

void SendmailTransport::clear()
{
    files_.clear();
    captured_.clear();
}

} // namespace Mail
} // namespace nova
