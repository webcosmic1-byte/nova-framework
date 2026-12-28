# Events / Listeners

Header: `#include <nova/Events.hpp>` (ya `nova/Events/Event.hpp`, `nova/Events/EventDispatcher.hpp`)

`nova::EventDispatcher` — Laravel jaisa event system: listeners register karo, events
dispatch karo. `nova::Event` = `{name, payload}` (payload `nova::Json`).

```cpp
#include <nova/Events.hpp>

nova::EventDispatcher events;

events.listen("user.registered", [](const nova::Event& e) {
    std::cout << e.payload["email"].asString() << "\n";
});

nova::Json payload = nova::Json::object();
payload["email"] = nova::Json("a@b.com");

events.dispatch("user.registered", payload);   // -> 1 (kitne listeners chale)
```

## Register

| Method | Kya karta hai |
|---|---|
| `listen(name, listener)` | listener add karo; id wapas (forget ke liye) |
| `listen({name1, name2}, listener)` | ek listener, kai naam par |
| `once(name, listener)` | sirf pehli dispatch par chale, phir hat jaaye |
| `dispatch(name, payload = Json())` | event bhejo — kitne listeners chale, wo return |
| `dispatch(Event)` | `nova::Event` object se bhi |

Listener ka signature: `void(const nova::Event&)`.

## Wildcard

`"user.*"` — `user.` se shuru hone wala koi bhi naam (`user.created`, `user.deleted`).
`"user"` aur `"users.created"` match nahi karte.

```cpp
events.listen("user.*", [](const nova::Event& e) { /* e.name = asli naam */ });
```

## Remove

| Method | Kya karta hai |
|---|---|
| `forget(id)` | ek listener hatao (`true` = hata) |
| `forgetEvent("user.*")` | us naam/pattern ke saare listeners hatao (count wapas) |
| `flush()` | sab listeners saaf |

## Info

- `listenerCount(name)` — is naam par kitne listeners match karte hain
- `totalListeners()` — kul registered listeners
- `events()` — registered naam / patterns (`std::vector<std::string>`)

## Behaviour

- Listeners registration ke order me chalte hain
- Listener ke andar naya `listen()` ya `forget()` karna safe hai (dispatch ke waqt lock nahi hota)
- Listener ka exception `dispatch()` se bahar aata hai
- Khali `Listener` (`nullptr`) ignore hota hai

Example: `examples/events_example.cpp`
