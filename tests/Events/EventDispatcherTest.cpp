// ============================================================
//  nova::EventDispatcher self-check
// ============================================================

#include <nova/Test.hpp>
#include <nova/Events.hpp>

#include <string>
#include <vector>

using namespace nova;

NOVA_TEST_MAIN("nova::Events")

    // ---- listen + dispatch ----
    {
        EventDispatcher events;
        int calls = 0;
        std::string seenEmail;

        events.listen("user.registered", [&](const Event& e) {
            ++calls;
            seenEmail = e.payload["email"].asString();
        });

        Json payload = Json::object();
        payload["email"] = Json("a@b.com");

        NOVA_CHECK_EQ(events.dispatch("user.registered", payload), 1);
        NOVA_CHECK_EQ(calls, 1);
        NOVA_CHECK_STR_EQ(seenEmail, "a@b.com");

        // dusra event naam -> koi listener nahi
        NOVA_CHECK_EQ(events.dispatch("user.deleted"), 0);
        NOVA_CHECK_EQ(calls, 1);
    }

    // ---- kai listeners, order me ----
    {
        EventDispatcher events;
        std::string order;
        events.listen("x", [&](const Event&) { order += "a"; });
        events.listen("x", [&](const Event&) { order += "b"; });
        events.listen("x", [&](const Event&) { order += "c"; });

        NOVA_CHECK_EQ(events.dispatch("x"), 3);
        NOVA_CHECK_STR_EQ(order, "abc");
    }

    // ---- once: ek hi baar ----
    {
        EventDispatcher events;
        int calls = 0;
        events.once("boot", [&](const Event&) { ++calls; });
        events.listen("boot", [&](const Event&) { ++calls; });

        NOVA_CHECK_EQ(events.dispatch("boot"), 2);
        NOVA_CHECK_EQ(calls, 2);

        NOVA_CHECK_EQ(events.dispatch("boot"), 1);   // once wala hat gaya
        NOVA_CHECK_EQ(calls, 3);
    }

    // ---- wildcard: "user.*" ----
    {
        EventDispatcher events;
        int calls = 0;
        events.listen("user.*", [&](const Event&) { ++calls; });

        NOVA_CHECK_EQ(events.dispatch("user.created"), 1);
        NOVA_CHECK_EQ(events.dispatch("user.deleted"), 1);
        NOVA_CHECK_EQ(events.dispatch("user"), 0);          // khali prefix
        NOVA_CHECK_EQ(events.dispatch("users.created"), 0); // prefix match nahi
        NOVA_CHECK_EQ(calls, 2);
    }

    // ---- ek listener, kai naam ----
    {
        EventDispatcher events;
        int calls = 0;
        events.listen(std::vector<std::string>{"a", "b"}, [&](const Event&) { ++calls; });
        NOVA_CHECK_EQ(events.dispatch("a"), 1);
        NOVA_CHECK_EQ(events.dispatch("b"), 1);
        NOVA_CHECK_EQ(calls, 2);
        NOVA_CHECK_EQ(events.listenerCount("a"), 1);
        NOVA_CHECK_EQ(events.listenerCount("b"), 1);
    }

    // ---- forget(id) ----
    {
        EventDispatcher events;
        int calls = 0;
        const int id = events.listen("ping", [&](const Event&) { ++calls; });
        events.listen("ping", [&](const Event&) { ++calls; });

        NOVA_CHECK_TRUE(events.forget(id));
        NOVA_CHECK_FALSE(events.forget(id));
        NOVA_CHECK_EQ(events.dispatch("ping"), 1);
        NOVA_CHECK_EQ(calls, 1);
    }

    // ---- forgetEvent + flush ----
    {
        EventDispatcher events;
        events.listen("a", [](const Event&) {});
        events.listen("a", [](const Event&) {});
        events.listen("b", [](const Event&) {});

        NOVA_CHECK_EQ(events.forgetEvent("a"), 2);
        NOVA_CHECK_EQ(events.listenerCount("a"), 0);
        NOVA_CHECK_EQ(events.listenerCount("b"), 1);

        events.flush();
        NOVA_CHECK_EQ(static_cast<int>(events.totalListeners()), 0);
        NOVA_CHECK_EQ(events.listenerCount("b"), 0);
    }

    // ---- info ----
    {
        EventDispatcher events;
        NOVA_CHECK_EQ(static_cast<int>(events.totalListeners()), 0);
        events.listen("x", [](const Event&) {});
        events.listen("y", [](const Event&) {});
        NOVA_CHECK_EQ(static_cast<int>(events.totalListeners()), 2);
        NOVA_CHECK_EQ(static_cast<int>(events.events().size()), 2);
        NOVA_CHECK_STR_EQ(events.events()[0], "x");
    }

    // ---- Event object se dispatch ----
    {
        EventDispatcher events;
        std::string got;
        events.listen("order.paid", [&](const Event& e) { got = e.name; });

        Event ev("order.paid", Json::object());
        NOVA_CHECK_EQ(events.dispatch(ev), 1);
        NOVA_CHECK_STR_EQ(got, "order.paid");
    }

    // ---- listener ke andar naya listener add karna (deadlock nahi) ----
    {
        EventDispatcher events;
        int second = 0;
        events.listen("first", [&](const Event&) {
            events.listen("second", [&](const Event&) { ++second; });
        });

        NOVA_CHECK_EQ(events.dispatch("first"), 1);
        NOVA_CHECK_EQ(events.dispatch("second"), 1);
        NOVA_CHECK_EQ(second, 1);
    }

    // ---- khali listener ignore ----
    {
        EventDispatcher events;
        NOVA_CHECK_EQ(events.listen("x", EventDispatcher::Listener()), 0);
        NOVA_CHECK_EQ(static_cast<int>(events.totalListeners()), 0);
    }

NOVA_TEST_END()
