// ============================================================
//  nova::EventBus — non-template hissa (storage, snapshot, queue)
//
//  Template API (on/once/emit/queue/listenerCount/off<Event>) header me hai;
//  yahan wo kaam hai jo type-erased hai — listener list rakhna, dispatch ke
//  waqt snapshot lena, queued events drain karna.
// ============================================================

#include <nova/Game/EventBus.hpp>

#include <algorithm>
#include <utility>

namespace nova {

// ---- register ----

EventBus::ListenerId EventBus::addListener(const std::type_index& type,
                                           std::function<void(const void*)> fn,
                                           bool once)
{
    Entry entry;
    entry.id = nextId_++;
    entry.fn = std::move(fn);
    entry.once = once;

    const ListenerId id = entry.id;
    buckets_[type].push_back(std::move(entry));
    alive_.insert(id);
    return id;
}

EventBus::ListenerId EventBus::onAny(AnyHandler handler)
{
    const ListenerId id = nextId_++;
    anyHandlers_.emplace_back(id, std::move(handler));
    alive_.insert(id);
    return id;
}

// ---- remove ----

bool EventBus::off(ListenerId id)
{
    if (id == kInvalidListener) return false;
    if (alive_.erase(id) == 0) return false;   // pehle hi nahi tha

    for (auto& bucket : buckets_) {
        std::vector<Entry>& entries = bucket.second;
        for (std::size_t i = 0; i < entries.size(); ++i) {
            if (entries[i].id != id) continue;
            entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    }

    for (std::size_t i = 0; i < anyHandlers_.size(); ++i) {
        if (anyHandlers_[i].first != id) continue;
        anyHandlers_.erase(anyHandlers_.begin() + static_cast<std::ptrdiff_t>(i));
        break;
    }
    return true;
}

int EventBus::removeType(const std::type_index& type)
{
    auto it = buckets_.find(type);
    if (it == buckets_.end()) return 0;

    int removed = 0;
    for (const Entry& entry : it->second) {
        if (alive_.erase(entry.id) > 0) ++removed;
    }
    it->second.clear();
    buckets_.erase(it);
    return removed;
}

std::size_t EventBus::countOf(const std::type_index& type) const
{
    auto it = buckets_.find(type);
    if (it == buckets_.end()) return 0;
    std::size_t count = 0;
    for (const Entry& entry : it->second) {
        if (!entry.consumed) ++count;      // jo snapshot me le liya gaya hai wo gayab samjho
    }
    return count;
}

std::size_t EventBus::totalListeners() const
{
    std::size_t total = anyHandlers_.size();
    for (const auto& bucket : buckets_) {
        for (const Entry& entry : bucket.second) {
            if (!entry.consumed) ++total;
        }
    }
    return total;
}

std::size_t EventBus::queuedCount() const
{
    return queue_.size();
}

void EventBus::clear()
{
    buckets_.clear();
    anyHandlers_.clear();
    alive_.clear();
    queue_.clear();
}

// ---- dispatch helpers ----

std::vector<EventBus::Entry> EventBus::takeSnapshot(const std::type_index& type)
{
    auto it = buckets_.find(type);
    if (it == buckets_.end()) return {};

    std::vector<Entry>& entries = it->second;
    std::vector<Entry> snapshot;
    snapshot.reserve(entries.size());
    for (Entry& entry : entries) {
        if (entry.consumed) continue;          // ek once listener ek hi baar snapshot me
        snapshot.push_back(entry);
        if (entry.once) {
            // once listener ko turant "le liya" mark karo taaki handler ke andar
            // ho raha nested emit use dobara na chalaye. Par alive_ se abhi nahi
            // hataate — dispatch ke beech off() use rok sake; fire hone ke baad
            // emit() hi use alive_ + bucket se hata deta hai.
            entry.consumed = true;
        }
    }
    return snapshot;
}

bool EventBus::isAlive(ListenerId id) const
{
    return alive_.find(id) != alive_.end();
}

void EventBus::fireAny(const std::type_index& type)
{
    if (anyHandlers_.empty()) return;

    // snapshot: handler ke andar onAny/off ho to bhi safe
    const std::vector<std::pair<ListenerId, AnyHandler>> snapshot = anyHandlers_;
    for (const auto& handler : snapshot) {
        if (!isAlive(handler.first)) continue;
        handler.second(type);
    }
}

int EventBus::dispatchQueued()
{
    if (queue_.empty()) return 0;

    // jo abhi queue me hai wahi is baar chalta hai; isi dispatch ke dauran
    // queue hua event agle dispatchQueued() me jaayega
    std::deque<std::function<void()>> pending;
    pending.swap(queue_);

    int dispatched = 0;
    for (std::function<void()>& run : pending) {
        run();
        ++dispatched;
    }
    return dispatched;
}

} // namespace nova
