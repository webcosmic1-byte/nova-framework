// ============================================================
//  nova::Mail::MailBuilder — fluent builder + template bodies
// ============================================================

#include <nova/Mail/MailBuilder.hpp>

#include <nova/View/Template.hpp>

#include <fstream>
#include <sstream>

namespace nova {
namespace Mail {

std::string renderTemplate(const std::string& source, const Json& data)
{
    Template tpl;
    tpl.setEscape(false);          // mail body me HTML escape nahi chahiye
    return tpl.render(source, data);
}

namespace {

// template file ka raw source (render baad me, data ke saath hota hai)
std::string readTemplateFile(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw MailError("mail: template file nahi mili: " + path);
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

} // namespace

std::string renderTemplateFile(const std::string& path, const Json& data)
{
    return renderTemplate(readTemplateFile(path), data);
}

MailBuilder::MailBuilder() : data_(Json::object()) {}

MailBuilder& MailBuilder::from(const std::string& address) { message_.setFrom(address); return *this; }
MailBuilder& MailBuilder::to(const std::string& address) { message_.addTo(address); return *this; }
MailBuilder& MailBuilder::cc(const std::string& address) { message_.addCc(address); return *this; }
MailBuilder& MailBuilder::bcc(const std::string& address) { message_.addBcc(address); return *this; }
MailBuilder& MailBuilder::replyTo(const std::string& address) { message_.setReplyTo(address); return *this; }
MailBuilder& MailBuilder::subject(const std::string& value) { message_.setSubject(value); return *this; }

MailBuilder& MailBuilder::header(const std::string& name, const std::string& value)
{
    message_.addHeader(name, value);
    return *this;
}

MailBuilder& MailBuilder::text(const std::string& body) { message_.setText(body); return *this; }
MailBuilder& MailBuilder::html(const std::string& body) { message_.setHtml(body); return *this; }

MailBuilder& MailBuilder::attach(const std::string& filename, const std::string& content, const std::string& mime)
{
    message_.attach(filename, content, mime);
    return *this;
}

MailBuilder& MailBuilder::attach(const Attachment& file)
{
    message_.attach(file);
    return *this;
}

MailBuilder& MailBuilder::templateSource(const std::string& source, const Json& data)
{
    textSource_ = source;
    templateData(data);
    return *this;
}

MailBuilder& MailBuilder::templateFile(const std::string& path, const Json& data)
{
    textSource_ = readTemplateFile(path);   // file padho, render build me data ke saath
    templateData(data);
    return *this;
}

MailBuilder& MailBuilder::htmlTemplateSource(const std::string& source, const Json& data)
{
    htmlSource_ = source;
    templateData(data);
    return *this;
}

MailBuilder& MailBuilder::htmlTemplateFile(const std::string& path, const Json& data)
{
    htmlSource_ = readTemplateFile(path);
    templateData(data);
    return *this;
}

MailBuilder& MailBuilder::templateData(const Json& data)
{
    if (data.isObject()) data_.update(data);
    return *this;
}

MailBuilder& MailBuilder::with(const std::string& key, const Json& value)
{
    if (!data_.isObject()) data_ = Json::object();
    data_[key] = value;
    return *this;
}

MailBuilder& MailBuilder::encoding(Message::Encoding value)
{
    message_.setEncoding(value);
    return *this;
}

Message MailBuilder::build() const
{
    Message out = message_;
    if (!textSource_.empty()) out.setText(renderTemplate(textSource_, data_));
    if (!htmlSource_.empty()) out.setHtml(renderTemplate(htmlSource_, data_));
    return out;
}

} // namespace Mail
} // namespace nova
