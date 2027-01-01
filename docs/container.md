# Container (dependency injection)

Header: `#include <nova/Container.hpp>`
(ya sab kuch ek saath: `#include <nova/App.hpp>`)

Chhota DI container: interface ko implementation se jodo, constructor ki
dependencies khud resolve ho jayein, aur galat wiring par crash ki jagah
`nova::ContainerError` aaye.

```cpp
#include <nova/Container.hpp>

class Logger { public: virtual ~Logger() = default; virtual void log(const std::string&) = 0; };
class FileLogger : public Logger { public: void log(const std::string& m) override { /* ... */ } };

class Mailer {
public:
    using Deps = nova::DepsList<Logger>;            // ctor ki dependencies
    explicit Mailer(std::shared_ptr<Logger> logger) : logger_(std::move(logger)) {}
private:
    std::shared_ptr<Logger> logger_;
};

nova::Container c;
c.bind<Logger, FileLogger>(nova::Scope::Singleton);   // interface -> impl

auto mailer = c.get<Mailer>();                        // Logger khud resolve hua
c.singleton<Config>([](nova::Container& c) { return Config::load("app.env"); });
c.instance<Clock>(std::make_shared<SystemClock>());
auto thing = c.make<Thing>(1, 2, 3);                  // seedha constructor
```

## Scopes

| Scope | Matlab |
|---|---|
| `Scope::Transient` | har `get()` par naya object (default) |
| `Scope::Singleton` | poore container me ek hi object (cache hota hai) |
| `Scope::Scoped` | `clearScope()` tak ek hi object — ek request = ek scope |

`clearScope()` sirf Scoped cache saaf karta hai (request khatam hone par bulao).
`clear()` sab kuch saaf karta hai — uske baad container wapas khaali.

## API

| Member | Kya karta hai |
|---|---|
| `bind<Interface, Impl>(Scope = Transient)` | interface ke liye implementation register; `Impl` ko `Interface` se derive karna chahiye (`static_assert`) |
| `singleton<T>()` | `T` ko singleton banao, auto-wiring se banega |
| `singleton<T>(factory)` | factory `(Container&) -> T` / `T*` / `shared_ptr<T>` |
| `instance<T>(shared_ptr<T>)` | pehle se bana object — container sirf reference rakhta hai |
| `instance<T>(T*)` | raw pointer, ownership container le leta hai |
| `autoregister<T>(Scope = Transient)` | `T` ko bina interface ke register karo |
| `get<T>()` | resolve karo; register nahi hai to auto-wire (transient) |
| `tryGet<T>()` | `get<T>()` jaisa, par fail par `nullptr` |
| `make<T>(args...)` | seedha `make_shared<T>(args...)`, koi dep resolve nahi |
| `has<T>()` | `T` registered hai? |
| `canConstruct<T>()` | bina register kiye ban sakta hai? (`Deps` hai ya default ctor) |
| `size()`, `empty()`, `isResolving()` | jankari |
| `clearScope()`, `clear()` | caches / sab kuch saaf |

Free helpers:

| Naam | Kya karta hai |
|---|---|
| `nova::DepsList<A, B>` | dependencies ki list — `using Deps = DepsList<A, B>;` |
| `nova::AutoRegister<T>::apply(container, scope)` | `T` ko container me daal do |
| `NOVA_AUTOREGISTER(container, Type)` | wahi macro se |

## Auto-wiring

Class me `using Deps = nova::DepsList<A, B>;` likh do. Container
`get<T>()` par `A` aur `B` resolve karke constructor ko `std::shared_ptr<A>`,
`std::shared_ptr<B>` ke roop me deta hai — kram wahi rehta hai jo `DepsList`
me hai.

```cpp
class Notifier {
public:
    using Deps = nova::DepsList<Logger, Mailer>;
    Notifier(std::shared_ptr<Logger> logger, std::shared_ptr<Mailer> mailer);
};
```

`Deps` nahi hai to `T()` (default constructor) try hota hai.

## Circular dependency

`A -> B -> A` jaisi wiring par container ek "abhi resolve ho raha hai" stack
rakhta hai aur `nova::ContainerError` throw karta hai:

```
nova::Container: circular dependency detected while resolving ...
```

Koi stack overflow ya hang nahi. Error ke baad container saaf rehta hai —
dobara `get<A>()` bula sakte ho.

## Kya configure karna padta hai

- Koi global state nahi — har `nova::Container` apna alag hai.
- `bind`/`instance` par `Interface` aur `Impl` ke beech inheritance honi
  chahiye (warna compile error).
- Factory lambda ke andar naye bindings register kar sakte ho, par aisa mat
  karo ki wahi type khud ko resolve kare (wo cycle error dega).
- `Deps` wale constructor ka har parameter `std::shared_ptr<X>` hona chahiye.
- Multi-thread: `get()`/`bind()` thread-safe nahi hai — container setup
  start-up par karo, ya har thread ka apna container rakho.
