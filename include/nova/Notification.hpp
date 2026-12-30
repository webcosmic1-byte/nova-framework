#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>
#include <nova/Mail/Transport.hpp>
#include <nova/Mail/Message.hpp>

namespace nova {
namespace Notifications {

// ============================================================
//  nova::Notifications — Laravel jaisa notification system
//
//  Usage:
//      nova::Notifications::Notification n("order.shipped");
//      n.via("mail").via("sms").with("order", 42).with("name", "Ravi");
//
//      nova::Notifications::NotificationManager manager;
//      manager.addChannel(std::make_shared<nova::Notifications::MailChannel>(logTransport));
//      manager.addChannel(std::make_shared<nova::Notifications::CallbackChannel>(
//          "sms", [](const Notification& n, const Notifiable& to) {
//              return ChannelResult::success();
//          }));
//
//      DispatchResult r = manager.send(n, {"ravi@example.com", "Ravi", "u-1"});
//      r.ok();                    // saare channels pass?
//      r.forChannel("mail").ok;
// ============================================================

class Notification {
public:
    explicit Notification(std::string name);

    Notification& via(const std::string& channel);       // kaun se channels par bhejna hai
    Notification& via(const std::vector<std::string>& channels);
    Notification& with(const std::string& key, const Json& value);   // data bag
    Notification& setData(const Json& data);

    const std::string& name() const { return name_; }
    const std::vector<std::string>& channels() const { return channels_; }
    const Json& data() const { return data_; }

private:
    std::string name_;
    std::vector<std::string> channels_;
    Json data_;
};

// jis ko notification ja rahi hai (email / naam / id)
struct Notifiable {
    std::string email;
    std::string name;
    std::string id;

    Notifiable() = default;
    Notifiable(std::string mail, std::string displayName = "", std::string identifier = "")
        : email(std::move(mail)), name(std::move(displayName)), id(std::move(identifier))
    {
    }
};

// ek channel ka result
struct ChannelResult {
    bool ok = false;
    std::string error;

    static ChannelResult success() { return ChannelResult{true, ""}; }
    static ChannelResult failure(const std::string& reason) { return ChannelResult{false, reason}; }
};

// ---- Channel interface ----
class Channel {
public:
    virtual ~Channel() = default;
    virtual std::string name() const = 0;
    virtual ChannelResult send(const Notification& notification, const Notifiable& notifiable) = 0;
};

// ---- custom channel hook ----
class CallbackChannel : public Channel {
public:
    using Handler = std::function<ChannelResult(const Notification&, const Notifiable&)>;

    CallbackChannel(std::string name, Handler handler);
    std::string name() const override { return name_; }
    ChannelResult send(const Notification& notification, const Notifiable& notifiable) override;

    std::size_t callCount() const { return calls_; }

private:
    std::string name_;
    Handler handler_;
    std::size_t calls_ = 0;
};

// ---- mail channel: template render karke transport se bhejta hai ----
class MailChannel : public Channel {
public:
    explicit MailChannel(std::shared_ptr<nova::Mail::Transport> transport);

    MailChannel& from(const std::string& address);
    MailChannel& subjectTemplate(const std::string& source);   // default "{{ $notification }}"
    MailChannel& textTemplate(const std::string& source);
    MailChannel& htmlTemplate(const std::string& source);
    MailChannel& templateData(const Json& extra);

    std::string name() const override { return "mail"; }
    ChannelResult send(const Notification& notification, const Notifiable& notifiable) override;

private:
    std::shared_ptr<nova::Mail::Transport> transport_;
    std::string from_;
    std::string subjectSource_ = "{{ $notification }}";
    std::string textSource_;
    std::string htmlSource_;
    Json extraData_;
};

// ---- dispatch result ----
struct ChannelOutcome {
    std::string channel;
    bool ok = false;
    std::string error;
};

class DispatchResult {
public:
    void add(const std::string& channel, const ChannelResult& result);

    const std::vector<ChannelOutcome>& outcomes() const { return outcomes_; }
    bool ok() const;                                   // sab channels pass
    std::size_t successCount() const;
    std::size_t failureCount() const;
    bool has(const std::string& channel) const;        // ye channel chala tha?
    ChannelOutcome forChannel(const std::string& channel) const;   // na mile -> ok=false

private:
    std::vector<ChannelOutcome> outcomes_;
};

// ---- manager ----
class NotificationManager {
public:
    void addChannel(std::shared_ptr<Channel> channel);
    std::shared_ptr<Channel> channel(const std::string& name) const;
    bool hasChannel(const std::string& name) const;
    std::size_t channelCount() const { return channels_.size(); }
    std::vector<std::string> channelNames() const;

    // notification ke `via()` channels par bhejo
    DispatchResult send(const Notification& notification, const Notifiable& notifiable);
    // shortcut: email se notifiable bana do
    DispatchResult send(const Notification& notification, const std::string& email,
                        const std::string& name = "");

private:
    std::map<std::string, std::shared_ptr<Channel>> channels_;
};

} // namespace Notifications
} // namespace nova
