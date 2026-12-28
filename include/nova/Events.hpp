#pragma once

// ============================================================
//  <nova/Events.hpp> — poora Events module ek include me
//
//      #include <nova/Events.hpp>
//      nova::EventDispatcher events;
//      events.listen("user.registered", [](const nova::Event& e) { ... });
//      events.dispatch("user.registered", payload);
// ============================================================

#include <nova/Events/Event.hpp>
#include <nova/Events/EventDispatcher.hpp>
