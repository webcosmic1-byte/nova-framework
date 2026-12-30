#pragma once

#include <string>
#include <vector>

#include <nova/Json/Json.hpp>
#include <nova/Mail/Message.hpp>

namespace nova {
namespace Mail {

// ============================================================
//  nova::Mail::MailBuilder — fluent builder + template bodies
//
//  Usage:
//      nova::Mail::MailBuilder()
//          .from("nova@example.com")
//          .to("user@example.com")
//          .subject("Aapka order")
//          .textTemplate("Namaste {{ $name }}, order #{{ $id }} ready hai.")
//          .with("name", "Ravi").with("id", 42)
//          .attach("bill.txt", "Rs 100")
//          .build();                 // -> nova::Mail::Message
//
//  Template body nova::Template se render hota hai (escape OFF — plain text ke
//  liye theek hai). File se bhi: templateFile("views/mail/welcome.nova", data).
// ============================================================
class MailBuilder {
public:
    MailBuilder();

    // ---- envelope / headers ----
    MailBuilder& from(const std::string& address);
    MailBuilder& to(const std::string& address);
    MailBuilder& cc(const std::string& address);
    MailBuilder& bcc(const std::string& address);
    MailBuilder& replyTo(const std::string& address);
    MailBuilder& subject(const std::string& value);
    MailBuilder& header(const std::string& name, const std::string& value);

    // ---- plain bodies ----
    MailBuilder& text(const std::string& body);
    MailBuilder& html(const std::string& body);

    // ---- attachments ----
    MailBuilder& attach(const std::string& filename, const std::string& content,
                        const std::string& mime = "application/octet-stream");
    MailBuilder& attach(const Attachment& file);

    // ---- template bodies (nova::Template + Json data) ----
    MailBuilder& templateSource(const std::string& source, const Json& data = Json::object());  // text body
    MailBuilder& templateFile(const std::string& path, const Json& data = Json::object());      // text body
    MailBuilder& htmlTemplateSource(const std::string& source, const Json& data = Json::object());
    MailBuilder& htmlTemplateFile(const std::string& path, const Json& data = Json::object());
    MailBuilder& templateData(const Json& data);          // data bag merge (naya jeetega)
    MailBuilder& with(const std::string& key, const Json& value);
    MailBuilder& encoding(Message::Encoding value);

    // ---- build ----
    Message build() const;
    const Json& data() const { return data_; }

private:
    Message message_;
    Json data_;
    std::string textSource_;
    std::string htmlSource_;
};

// Template source + data -> string (escape OFF). Mail ke andar bhi yahi use hota hai.
std::string renderTemplate(const std::string& source, const Json& data);
// File se template padh kar render karo. File na mile -> MailError.
std::string renderTemplateFile(const std::string& path, const Json& data);

} // namespace Mail
} // namespace nova
