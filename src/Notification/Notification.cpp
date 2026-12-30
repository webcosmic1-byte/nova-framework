// ============================================================
//  nova::Notifications — Notification, channels, manager
// ============================================================

#include <nova/Notification.hpp>

#include <nova/Mail/MailBuilder.hpp>

#include <exception>
#include <sstream>

namespace nova {
namespace Notifications {

// ---- Notification ----

Notification::Notification(std::string name) : name_(std::move(name)), data_(Json::object()) {}

Notification& Notification::via(const std::string& channel)
{
    channels_.push_back(channel);
    return *this;
}

Notification& Notification::via(const std::vector<std::string>& channels)
{
    channels_.insert(channels_.end(), channels.begin(), channels.end());
    return *this;
}

Notification& Notification::with(const std::string& key, const Json& value)
{
    if (!data_.isObject()) data_ = Json::object();
    data_[key] = value;
    return *this;
}

Notification& Notification::setData(const Json& data)
{
    data_ = data;
    return *this;
}

// ---- CallbackChannel ----

CallbackChannel::CallbackChannel(std::string name, Handler handler)
    : name_(std::move(name)), handler_(std::move(handler))
{
}

ChannelResult CallbackChannel::send(const Notification& notification, const Notifiable& notifiable)
{
    ++calls_;
    if (!handler_) return ChannelResult::failure("callback channel '" + name_ + "' me handler nahi hai");
    try {
        return handler_(notification, notifiable);
    } catch (const std::exception& e) {
        return ChannelResult::failure(e.what());
    }
}

// ---- MailChannel ----

MailChannel::MailChannel(std::shared_ptr<nova::Mail::Transport> transport)
    : transport_(std::move(transport)), extraData_(Json::object())
{
}

MailChannel& MailChannel::from(const std::string& address)
{
    from_ = address;
    return *this;
}

MailChannel& MailChannel::subjectTemplate(const std::string& source)
{
    subjectSource_ = source;
    return *this;
}

MailChannel& MailChannel::textTemplate(const std::string& source)
{
    textSource_ = source;
    return *this;
}

MailChannel& MailChannel::htmlTemplate(const std::string& source)
{
    htmlSource_ = source;
    return *this;
}

MailChannel& MailChannel::templateData(const Json& extra)
{
    if (extra.isObject()) extraData_.update(extra);
    return *this;
}

ChannelResult MailChannel::send(const Notification& notification, const Notifiable& notifiable)
{
    if (!transport_) return ChannelResult::failure("mail channel: transport set nahi hai");
    if (notifiable.email.empty()) return ChannelResult::failure("mail channel: notifiable ka email khali hai");

    try {
        // template data = extra + notification.data + $notification + $notifiable
        Json data = Json::object();
        if (extraData_.isObject()) data.update(extraData_);
        if (notification.data().isObject()) data.update(notification.data());
        data["notification"] = notification.name();
        data["notifiable"] = Json::object({{"email", notifiable.email},
                                           {"name", notifiable.name},
                                           {"id", notifiable.id}});

        nova::Mail::Message message;
        message.from = from_.empty() ? std::string("nova@localhost") : from_;
        message.to.push_back(notifiable.email);
        message.subject = nova::Mail::renderTemplate(subjectSource_, data);

        if (!textSource_.empty()) message.text = nova::Mail::renderTemplate(textSource_, data);
        if (!htmlSource_.empty()) message.html = nova::Mail::renderTemplate(htmlSource_, data);
        if (message.text.empty() && message.html.empty()) {
            message.text = "Notification: " + notification.name() + "\n" + notification.data().dump(2) + "\n";
        }

        transport_->send(message);
        return ChannelResult::success();
    } catch (const std::exception& e) {
        return ChannelResult::failure(e.what());
    }
}

// ---- DispatchResult ----

void DispatchResult::add(const std::string& channel, const ChannelResult& result)
{
    ChannelOutcome outcome;
    outcome.channel = channel;
    outcome.ok = result.ok;
    outcome.error = result.error;
    outcomes_.push_back(outcome);
}

bool DispatchResult::ok() const
{
    for (const auto& outcome : outcomes_) {
        if (!outcome.ok) return false;
    }
    return !outcomes_.empty();
}

std::size_t DispatchResult::successCount() const
{
    std::size_t n = 0;
    for (const auto& outcome : outcomes_) {
        if (outcome.ok) ++n;
    }
    return n;
}

std::size_t DispatchResult::failureCount() const
{
    return outcomes_.size() - successCount();
}

bool DispatchResult::has(const std::string& channel) const
{
    for (const auto& outcome : outcomes_) {
        if (outcome.channel == channel) return true;
    }
    return false;
}

ChannelOutcome DispatchResult::forChannel(const std::string& channel) const
{
    for (const auto& outcome : outcomes_) {
        if (outcome.channel == channel) return outcome;
    }
    ChannelOutcome missing;
    missing.channel = channel;
    missing.ok = false;
    missing.error = "channel chalaya hi nahi gaya: " + channel;
    return missing;
}

// ---- NotificationManager ----

void NotificationManager::addChannel(std::shared_ptr<Channel> channel)
{
    if (!channel) throw nova::Mail::MailError("notifications: channel null hai");
    channels_[channel->name()] = std::move(channel);
}

std::shared_ptr<Channel> NotificationManager::channel(const std::string& name) const
{
    const auto it = channels_.find(name);
    return it == channels_.end() ? nullptr : it->second;
}

bool NotificationManager::hasChannel(const std::string& name) const
{
    return channels_.find(name) != channels_.end();
}

std::vector<std::string> NotificationManager::channelNames() const
{
    std::vector<std::string> names;
    for (const auto& entry : channels_) names.push_back(entry.first);
    return names;
}

DispatchResult NotificationManager::send(const Notification& notification, const Notifiable& notifiable)
{
    DispatchResult result;
    for (const auto& name : notification.channels()) {
        const auto it = channels_.find(name);
        if (it == channels_.end()) {
            result.add(name, ChannelResult::failure("channel register nahi hai: " + name));
            continue;
        }
        try {
            result.add(name, it->second->send(notification, notifiable));
        } catch (const std::exception& e) {
            result.add(name, ChannelResult::failure(e.what()));
        }
    }
    if (notification.channels().empty()) {
        result.add("(none)", ChannelResult::failure("notification me koi channel (via) nahi diya"));
    }
    return result;
}

DispatchResult NotificationManager::send(const Notification& notification, const std::string& email,
                                         const std::string& name)
{
    return send(notification, Notifiable(email, name));
}

} // namespace Notifications
} // namespace nova
