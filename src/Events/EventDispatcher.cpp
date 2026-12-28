#include <nova/Events/EventDispatcher.hpp>

#include <utility>

namespace nova {

namespace {

// "user.*" -> user. se shuru hone wala koi bhi naam; warna exact match
bool wildcardMatch(const std::string& pattern, const std::string& name)
{
    if (pattern == name) return true;
    if (pattern.size() >= 2 && pattern.compare(pattern.size() - 2, 2, ".*") == 0) {
        const std::string prefix = pattern.substr(0, pattern.size() - 1);   // "user."
        return name.size() > prefix.size() && name.compare(0, prefix.size(), prefix) == 0;
    }
    return false;
}

} // namespace

int EventDispatcher::listen(const std::string& name, Listener listener)
{
    if (!listener) return 0;

    std::lock_guard<std::mutex> lock(mutex_);
    Entry entry;
    entry.id = nextId_++;
    entry.pattern = name;
    entry.listener = std::move(listener);
    entries_.push_back(std::move(entry));
    return entries_.back().id;
}

int EventDispatcher::listen(const std::vector<std::string>& names, Listener listener)
{
    int first = 0;
    for (const auto& name : names) {
        const int id = listen(name, listener);
        if (first == 0) first = id;
    }
    return first;
}

int EventDispatcher::once(const std::string& name, Listener listener)
{
    if (!listener) return 0;

    std::lock_guard<std::mutex> lock(mutex_);
    Entry entry;
    entry.id = nextId_++;
    entry.pattern = name;
    entry.listener = std::move(listener);
    entry.once = true;
    entries_.push_back(std::move(entry));
    return entries_.back().id;
}

bool EventDispatcher::forget(int id)
{
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = entries_.begin(); it != entries_.end(); ++it) {
        if (it->id == id) {
            entries_.erase(it);
            return true;
        }
    }
    return false;
}

int EventDispatcher::forgetEvent(const std::string& name)
{
    std::lock_guard<std::mutex> lock(mutex_);
    int removed = 0;
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (it->pattern == name) {
            it = entries_.erase(it);
            ++removed;
        } else {
            ++it;
        }
    }
    return removed;
}

void EventDispatcher::flush()
{
    std::lock_guard<std::mutex> lock(mutex_);
    entries_.clear();
}

int EventDispatcher::dispatch(const std::string& name, const Json& payload)
{
    return dispatch(Event(name, payload));
}

int EventDispatcher::dispatch(const Event& event)
{
    std::vector<Listener> toCall;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto it = entries_.begin(); it != entries_.end();) {
            if (wildcardMatch(it->pattern, event.name)) {
                toCall.push_back(it->listener);
                if (it->once) {
                    it = entries_.erase(it);   // ek hi baar
                } else {
                    ++it;
                }
            } else {
                ++it;
            }
        }
    }

    for (auto& listener : toCall) listener(event);
    return static_cast<int>(toCall.size());
}

int EventDispatcher::listenerCount(const std::string& name) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    int count = 0;
    for (const auto& entry : entries_) {
        if (wildcardMatch(entry.pattern, name)) ++count;
    }
    return count;
}

std::size_t EventDispatcher::totalListeners() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return entries_.size();
}

std::vector<std::string> EventDispatcher::events() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> out;
    out.reserve(entries_.size());
    for (const auto& entry : entries_) out.push_back(entry.pattern);
    return out;
}

} // namespace nova
