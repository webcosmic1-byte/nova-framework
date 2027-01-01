#pragma once

// ============================================================
//  <nova/Container.hpp> — dependency injection container
//
//      #include <nova/Container.hpp>
//
//      struct Logger { virtual ~Logger() = default; virtual void log(const std::string&) = 0; };
//      struct FileLogger : Logger { void log(const std::string& m) override { ... } };
//
//      class Mailer {
//      public:
//          using Deps = nova::DepsList<Logger>;      // constructor ki dependencies
//          explicit Mailer(std::shared_ptr<Logger> logger) : logger_(logger) {}
//      private:
//          std::shared_ptr<Logger> logger_;
//      };
//
//      nova::Container c;
//      c.bind<Logger, FileLogger>(nova::Scope::Singleton);   // interface -> impl
//      auto mailer = c.get<Mailer>();                        // deps khud resolve hue
//
//      c.singleton<Config>([](nova::Container& c) { return Config::load("app.env"); });
//      c.instance<Clock>(std::make_shared<SystemClock>());
//      auto x = c.make<Thing>(1, 2, 3);                      // seedha constructor
//
//  Scopes:
//      Transient — har get() par naya object
//      Singleton — poore container me ek hi object (cached)
//      Scoped    — ek "scope" (ek request) me ek hi; clearScope() ke baad naya
//
//  Cycle: A -> B -> A jaisi dependency par ContainerError throw hota hai
//  (stack overflow / hang nahi).
//
//  Auto-wiring: agar type ka `using Deps = DepsList<A, B>;` hai to
//  get<T>() khud A aur B resolve karke T banata hai (register karne ki
//  zaroorat nahi). Deps me har item std::shared_ptr<X> ke roop me ctor ko
//  milta hai.
// ============================================================

#include <cstddef>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

namespace nova {

// Container ki har galti (circular dependency, ...).
class ContainerError : public std::runtime_error {
public:
    explicit ContainerError(const std::string& what) : std::runtime_error(what) {}
};

// Dependencies ki list — `using Deps = DepsList<A, B>;`
template <class... Ts>
struct DepsList {
};

// Binding ka jeevan-kaal.
enum class Scope {
    Transient,   // har get() par naya
    Singleton,   // ek hi instance, container ke saath jeeta hai
    Scoped       // clearScope() tak ek hi instance
};

namespace detail {

// Type ki pehchaan — ek per-type static ka address (typeid se sasta aur
// RTTI par depend nahi karta).
template <class T>
struct TypeKey {
    static const void* id()
    {
        static const char tag = 0;
        return &tag;
    }
};

// `using Deps = DepsList<...>;` hai ya nahi
template <class T, class = void>
struct HasDeps : std::false_type {
};

template <class T>
struct HasDeps<T, decltype(void(sizeof(typename T::Deps)))> : std::true_type {
};

} // namespace detail

// ============================================================
//  nova::Container
// ============================================================
class Container {
public:
    // Ek registration: kaise banao + kab tak rakho.
    struct Binding {
        Scope scope = Scope::Transient;
        std::function<std::shared_ptr<void>(Container&)> factory;
        std::shared_ptr<void> cached;      // Singleton ke liye
    };

    Container() = default;
    ~Container() = default;
    Container(const Container&) = delete;
    Container& operator=(const Container&) = delete;

    // ---- registration ----

    // Interface -> Impl (Impl, Interface se derive karta ho)
    template <class Interface, class Impl>
    Container& bind(Scope scope = Scope::Transient)
    {
        static_assert(std::is_base_of<Interface, Impl>::value,
                      "nova::Container::bind<Interface, Impl>: Impl ko Interface se derive karna chahiye");
        Binding b;
        b.scope = scope;
        b.factory = [](Container& c) -> std::shared_ptr<void> {
            std::shared_ptr<Impl> impl = c.construct<Impl>();
            std::shared_ptr<Interface> iface = impl;   // upcast typed code me hota hai
            return std::static_pointer_cast<void>(iface);
        };
        bindings_[detail::TypeKey<Interface>::id()] = std::move(b);
        return *this;
    }

    // T ko singleton banao — auto-wiring se banta hai (Deps ya default ctor)
    template <class T>
    Container& singleton()
    {
        return autoregister<T>(Scope::Singleton);
    }

    // T ko singleton banao — apni factory se. Factory ke args: (Container&).
    // Return kar sakta hai: T, T*, ya std::shared_ptr<T> (ya shared_ptr<Derived>).
    template <class T, class F, std::enable_if_t<std::is_invocable<F&, Container&>::value, int> = 0>
    Container& singleton(F&& factory)
    {
        using Fn = std::decay_t<F>;
        Binding b;
        b.scope = Scope::Singleton;
        b.factory = [f = Fn(std::forward<F>(factory))](Container& c) mutable -> std::shared_ptr<void> {
            std::shared_ptr<T> built = toShared<T>(f(c));
            return std::static_pointer_cast<void>(built);
        };
        bindings_[detail::TypeKey<T>::id()] = std::move(b);
        return *this;
    }

    // Pehle se bana hua object — container sirf reference rakhta hai
    template <class T>
    Container& instance(std::shared_ptr<T> object)
    {
        Binding b;
        b.scope = Scope::Singleton;
        b.cached = std::static_pointer_cast<void>(std::shared_ptr<T>(object));
        b.factory = [](Container&) -> std::shared_ptr<void> { return nullptr; };
        bindings_[detail::TypeKey<T>::id()] = std::move(b);
        return *this;
    }

    // Raw pointer — container ownership le leta hai
    template <class T>
    Container& instance(T* object)
    {
        return instance<T>(std::shared_ptr<T>(object));
    }

    // Register T bina kisi interface ke (auto-wiring se banega)
    template <class T>
    Container& autoregister(Scope scope = Scope::Transient)
    {
        Binding b;
        b.scope = scope;
        b.factory = [](Container& c) -> std::shared_ptr<void> {
            std::shared_ptr<T> built = c.construct<T>();
            return std::static_pointer_cast<void>(built);
        };
        bindings_[detail::TypeKey<T>::id()] = std::move(b);
        return *this;
    }

    // ---- nikalna ----

    // Registered type (ya auto-wire) — shared_ptr milta hai
    template <class T>
    std::shared_ptr<T> get()
    {
        const void* key = detail::TypeKey<T>::id();
        auto it = bindings_.find(key);
        if (it != bindings_.end()) {
            Binding& binding = it->second;
            return std::static_pointer_cast<T>(resolveBound(key, binding, typeid(T).name()));
        }
        // register nahi hai — Deps/default ctor se bana do (transient).
        // NOTE: if constexpr zaroori hai — warna abstract type (jaisa interface
        // Logger) ke liye make_shared<T>() compile hi nahi hota, chahe runtime
        // par binding mil hi jaye.
        if constexpr (detail::HasDeps<T>::value || std::is_default_constructible<T>::value) {
            ResolveGuard guard(*this, key, typeid(T).name());
            return construct<T>();
        } else {
            throw ContainerError(std::string("nova::Container: ") + typeid(T).name() +
                                 " registered nahi hai aur auto-wire bhi nahi ho sakta");
        }
    }

    // get() ka alias, nullptr-proof: na mile to nullptr
    template <class T>
    std::shared_ptr<T> tryGet()
    {
        if (!has<T>() && !canConstruct<T>()) {
            return nullptr;
        }
        try {
            return get<T>();
        } catch (const std::exception&) {
            return nullptr;
        }
    }

    // seedha constructor — koi registration nahi, koi dep resolve nahi
    template <class T, class... Args>
    std::shared_ptr<T> make(Args&&... args)
    {
        return std::make_shared<T>(std::forward<Args>(args)...);
    }

    // ---- jankari ----

    template <class T>
    bool has() const
    {
        return bindings_.find(detail::TypeKey<T>::id()) != bindings_.end();
    }

    // bina register kiye ban sakta hai? (Deps ya default ctor)
    template <class T>
    bool canConstruct() const
    {
        return detail::HasDeps<T>::value || std::is_default_constructible<T>::value;
    }

    std::size_t size() const { return bindings_.size(); }
    bool empty() const { return bindings_.empty(); }
    bool isResolving() const { return !resolving_.empty(); }

    // ---- safai ----

    // sab kuch (bindings + caches) — uske baad container wapas khaali
    void clear()
    {
        bindings_.clear();
        scopedCache_.clear();
        resolving_.clear();
    }

    // sirf Scoped bindings ka cache (ek request khatam)
    void clearScope() { scopedCache_.clear(); }

    // ---- auto-wiring ke andar ----

    // Deps hai to usse, warna default constructor
    template <class T>
    std::shared_ptr<T> construct()
    {
        if constexpr (detail::HasDeps<T>::value) {
            return constructWith<T>(typename T::Deps{});
        } else {
            return std::make_shared<T>();
        }
    }

    template <class T, class... Ds>
    std::shared_ptr<T> constructWith(DepsList<Ds...>)
    {
        return std::make_shared<T>(get<Ds>()...);
    }

private:
    // ek type jo abhi resolve ho raha hai (cycle pakadne ke liye)
    struct ResolveGuard {
        Container& owner;
        const void* key;
        ResolveGuard(Container& o, const void* k, const char* name);
        ~ResolveGuard();
        ResolveGuard(const ResolveGuard&) = delete;
        ResolveGuard& operator=(const ResolveGuard&) = delete;
    };

    // binding chalao — scope/cache/cycle sab yahin
    std::shared_ptr<void> resolveBound(const void* key, Binding& binding, const char* name);

    template <class T, class V>
    static std::shared_ptr<T> toShared(V&& value)
    {
        using D = std::decay_t<V>;
        if constexpr (std::is_convertible<D, std::shared_ptr<T>>::value) {
            return std::shared_ptr<T>(std::forward<V>(value));
        } else if constexpr (std::is_pointer<D>::value) {
            return std::shared_ptr<T>(value);
        } else {
            return std::make_shared<T>(std::forward<V>(value));
        }
    }

    std::unordered_map<const void*, Binding> bindings_;
    std::unordered_map<const void*, std::shared_ptr<void>> scopedCache_;
    std::vector<const void*> resolving_;
};

// ============================================================
//  AutoRegister — "is class ko container me daal do" ka helper
//
//      nova::AutoRegister<Mailer>::apply(container);          // transient
//      nova::AutoRegister<Mailer>::apply(container, nova::Scope::Singleton);
//
//  ya macro se:
//      NOVA_AUTOREGISTER(container, Mailer);
// ============================================================
template <class T>
struct AutoRegister {
    static void apply(Container& container, Scope scope = Scope::Transient)
    {
        container.autoregister<T>(scope);
    }
};

#define NOVA_AUTOREGISTER(container, Type) (container).autoregister<Type>()

} // namespace nova
