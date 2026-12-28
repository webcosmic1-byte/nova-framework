#pragma once

#include <string>
#include <utility>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::Event — ek event: naam + payload (Json)
//
//      nova::Event e("user.registered", nova::Json::object());
//      e.name;       // "user.registered"
//      e.payload;    // Json
// ============================================================
struct Event {
    std::string name;
    Json payload;

    Event() = default;
    Event(std::string eventName, Json eventPayload = Json())
        : name(std::move(eventName)), payload(std::move(eventPayload))
    {
    }
};

} // namespace nova
