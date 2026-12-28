// ============================================================
//  nova::Events — chhota example (listen, once, wildcard, dispatch)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_events_example
// ============================================================

#include <nova/Events.hpp>

#include <iostream>

int main()
{
    nova::EventDispatcher events;

    // ek listener
    events.listen("user.registered", [](const nova::Event& e) {
        std::cout << "  [listener] naya user: " << e.payload["email"].asString() << "\n";
    });

    // once — sirf pehli baar
    events.once("user.registered", [](const nova::Event&) {
        std::cout << "  [once] welcome mail bheja\n";
    });

    // wildcard — user.*
    events.listen("user.*", [](const nova::Event& e) {
        std::cout << "  [wildcard] event: " << e.name << "\n";
    });

    nova::Json payload = nova::Json::object();
    payload["email"] = nova::Json("a@b.com");

    std::cout << "dispatch user.registered -> " << events.dispatch("user.registered", payload) << "\n";
    std::cout << "dispatch user.deleted    -> " << events.dispatch("user.deleted") << "\n";
    std::cout << "dispatch user.registered -> " << events.dispatch("user.registered", payload) << "\n";

    std::cout << "listeners: " << events.totalListeners() << "\n";
    events.forgetEvent("user.*");
    std::cout << "after forgetEvent(user.*): " << events.totalListeners() << "\n";

    return 0;
}
