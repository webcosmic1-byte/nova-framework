#pragma once

#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>
#include <nova/Mail/Message.hpp>
#include <nova/Mail/Transport.hpp>
#include <nova/Notification.hpp>
#include <nova/Queue/JobRegistry.hpp>
#include <nova/Queue/Queue.hpp>
#include <nova/Queue/Worker.hpp>

namespace nova {

// ============================================================
//  nova::MailTemplate — email template (subject + html + text) + layout
//
//  Chhota apna renderer hai (nova::Template alag engine hai — uska
//  {{ $var }} syntax email ke liye heavy tha):
//
//      {{ name }}                 value (html part me HTML-escape hota hai)
//      {{{ rawHtml }}}            value, bina escape
//      {{ a.b.c }}                nested Json path
//      {{#if paid}} ... {{else}} ... {{/if}}
//      {{#each items}} {{this}} {{@index}} {{@first}} {{@last}} {{/each}}
//      {{#each map}} {{@key}} ... {{/each}}
//      {{! comment }}             hata diya jata hai
//
//  Usage:
//      nova::MailTemplate tpl("welcome",
//          "Namaste {{ name }}!",
//          "<p>Hi {{ name }}, aapka order {{ order.id }} ready hai.</p>",
//          "Hi {{ name }}, order {{ order.id }} ready hai.");
//      tpl.from("no-reply@shop.in").layout("<html><body>{{{content}}}</body></html>");
//      tpl.with("company", "Nova Shop");
//
//      nova::Mail::Message msg = tpl.build("ravi@example.com", {{"name", "Ravi"}});
//      // ya queue par:
//      nova::MailJob::push(queue, tpl, "ravi@example.com", {{"name", "Ravi"}});
//
//  Layout ke andar content {{{content}}} par aata hai (escape nahi hota).
// ============================================================

// template galat (band nahi hua {{#if}}, khaali tag...)
class MailTemplateError : public std::runtime_error {
public:
    explicit MailTemplateError(const std::string& what) : std::runtime_error(what) {}
};

// chhota {{var}} / {{#if}} / {{#each}} renderer (escapeHtml=true -> & < > " ' escape)
class MailTemplateRenderer {
public:
    static std::string render(const std::string& source, const Json& data,
                              bool escapeHtml = false);
    // source me use hue variable ke naam (sorted, unique) — test/debug ke liye
    static std::vector<std::string> variables(const std::string& source);
    // value sach hai? (khaali string / 0 / false / khaali list / null -> false)
    static bool truthy(const Json& value);
};

class MailTemplate {
public:
    MailTemplate();
    MailTemplate(std::string name, std::string subject, std::string html, std::string text = "");

    // ---- setters ----
    MailTemplate& name(const std::string& value);
    MailTemplate& subject(const std::string& source);
    MailTemplate& html(const std::string& source);
    MailTemplate& text(const std::string& source);
    // layout me {{{content}}} ki jagah rendered html aata hai
    MailTemplate& layout(const std::string& layoutHtml);
    MailTemplate& from(const std::string& address);
    MailTemplate& replyTo(const std::string& address);
    MailTemplate& escapeHtml(bool on);              // default true
    MailTemplate& with(const std::string& key, const Json& value);   // default data
    MailTemplate& data(const Json& values);                          // default data merge

    // ---- getters ----
    const std::string& name() const { return name_; }
    const std::string& subjectSource() const { return subject_; }
    const std::string& htmlSource() const { return html_; }
    const std::string& textSource() const { return text_; }
    const std::string& layoutSource() const { return layout_; }
    const std::string& fromAddress() const { return from_; }
    bool escapeEnabled() const { return escapeHtml_; }
    const Json& defaultData() const { return data_; }
    bool empty() const { return subject_.empty() && html_.empty() && text_.empty(); }

    // ---- render ----
    // subject/text escape nahi hote; html escape hota hai (escapeHtml(false) se band)
    std::string renderSubject(const Json& data = Json()) const;
    std::string renderHtml(const Json& data = Json()) const;    // layout ke saath
    std::string renderText(const Json& data = Json()) const;
    // template ka default data + caller ka data (caller jeetta hai)
    Json mergedData(const Json& data) const;

    // ---- build ----
    Mail::Message build(const std::string& to, const Json& data = Json()) const;
    Mail::Message build(const std::vector<std::string>& to, const Json& data = Json()) const;
    // pehle se bane message par sirf subject/body bhar do
    Mail::Message applyTo(Mail::Message message, const Json& data = Json()) const;

private:
    std::string name_;
    std::string subject_;
    std::string html_;
    std::string text_;
    std::string layout_;
    std::string from_;
    std::string replyTo_;
    bool escapeHtml_ = true;
    Json data_ = Json::object();
};

// ============================================================
//  nova::MailJob — rendered mail ko nova::Queue par daalo, baad me bhejo
//
//      nova::Queue queue;                                   // memory / file
//      std::string id = nova::MailJob::push(queue, tpl, "ravi@example.com", data);
//
//      nova::Worker worker(queue);
//      nova::MailJob::registerHandler(worker, transport);   // "mail.send" handler
//      worker.run(10);                                      // bhej dega
//
//  Payload JSON hai (from/to/cc/bcc/replyTo/subject/text/html/headers),
//  isliye FileQueue ke saath process restart ke baad bhi chalta hai.
//  Attachments payload me nahi jaate — unhe worker ke andar add karo.
// ============================================================
class MailJob {
public:
    static std::string jobName();                    // "mail.send"

    static Json payloadFromMessage(const Mail::Message& message);
    static Mail::Message messageFromPayload(const Json& payload);

    // template render karke queue par daalo; job id wapas
    static std::string push(Queue& queue, const MailTemplate& tpl, const std::string& to,
                            const Json& data = Json(), int delaySeconds = 0);
    static std::string push(Queue& queue, const Mail::Message& message, int delaySeconds = 0);

    // payload -> message -> transport. fail par error set + false
    static bool handle(const Json& payload, Mail::Transport& transport,
                       std::string* error = nullptr);

    // worker / registry me "mail.send" handler daal do
    static void registerHandler(JobRegistry& registry, std::shared_ptr<Mail::Transport> transport);
    static void registerHandler(Worker& worker, std::shared_ptr<Mail::Transport> transport);
};

// ============================================================
//  nova::MailTemplateChannel — Notification system ka "mail" channel,
//  par body MailTemplate se banti hai (subject/html/text template).
//
//      auto transport = std::make_shared<nova::Mail::LogTransport>();
//      auto channel = std::make_shared<nova::MailTemplateChannel>(transport, tpl);
//      manager.addChannel(channel);
//
//  Render data = template ka default data + notification ka data bag
//  + {"notification": <naam>, "notifiable": {"email","name","id"}}
// ============================================================
class MailTemplateChannel : public Notifications::Channel {
public:
    MailTemplateChannel(std::shared_ptr<Mail::Transport> transport, MailTemplate tpl);

    MailTemplateChannel& from(const std::string& address);
    MailTemplateChannel& with(const std::string& key, const Json& value);

    std::string name() const override { return "mail"; }
    Notifications::ChannelResult send(const Notifications::Notification& notification,
                                      const Notifications::Notifiable& notifiable) override;

    std::size_t sent() const { return sent_; }
    std::size_t failed() const { return failed_; }
    const std::string& lastError() const { return lastError_; }

private:
    std::shared_ptr<Mail::Transport> transport_;
    MailTemplate tpl_;
    Json extraData_ = Json::object();
    std::size_t sent_ = 0;
    std::size_t failed_ = 0;
    std::string lastError_;
};

} // namespace nova
