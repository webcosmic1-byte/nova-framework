#pragma once

#include <cstddef>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include <nova/Events/Event.hpp>

namespace nova {

// ============================================================
//  nova::EventDispatcher — Events / Listeners (Laravel jaisa)
//
//  Usage:
//      nova::EventDispatcher events;
//
//      // sunna (listen)
//      events.listen("user.registered", [](const nova::Event& e) {
//          std::cout << e.payload["email"].asString() << "\n";
//      });
//
//      // ek hi baar
//      events.once("user.registered", [](const nova::Event&) { ... });
//
//      // wildcard: "user.*" -> user.created, user.deleted ...
//      events.listen("user.*", [](const nova::Event& e) { ... });
//
//      // bhejna (dispatch) — kitne listeners chale, wo return
//      events.dispatch("user.registered", payload);
//
//      // hatana
//      events.forget(id);              // ek listener (listen() ka return)
//      events.forgetEvent("user.*");   // us naam/pattern ke saare
//      events.flush();                 // sab
//
//  Listeners registration ke order me chalte hain. Listener ke andar naya
//  listener add karna ya hatana safe hai (dispatch ke waqt lock chhoota hai).
//  Listener ka exception bahar aata hai (dispatch se).
// ============================================================
class EventDispatcher {
public:
    using Listener = std::function<void(const Event&)>;

    EventDispatcher() = default;

    // ---- register ----
    int listen(const std::string& name, Listener listener);              // id wapas
    int listen(const std::vector<std::string>& names, Listener listener); // ek listener, kai naam
    int once(const std::string& name, Listener listener);                // ek hi baar chale

    // ---- remove ----
    bool forget(int id);
    int forgetEvent(const std::string& name);   // kitne hate, wo return
    void flush();

    // ---- fire ----
    int dispatch(const std::string& name, const Json& payload = Json());
    int dispatch(const Event& event);

    // ---- info ----
    int listenerCount(const std::string& name) const;   // is naam par kitne match karte hain
    std::size_t totalListeners() const;
    std::vector<std::string> events() const;            // registered naam / patterns

private:
    struct Entry {
        int id = 0;
        std::string pattern;
        Listener listener;
        bool once = false;
    };

    mutable std::mutex mutex_;
    std::vector<Entry> entries_;
    int nextId_ = 1;
};

} // namespace nova
