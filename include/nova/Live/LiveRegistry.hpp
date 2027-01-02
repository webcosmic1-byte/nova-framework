#pragma once

// ============================================================
//  nova::Live::LiveRegistry — "name -> component factory" ka chhota map
//
//  Snapshot ke memo.name se component wapas banane ke liye transport
//  agent isi ko use karta hai:
//
//      nova::Live::LiveRegistry registry;
//      registry.add("counter", [] { return std::make_shared<Counter>(); });
//
//      auto c = registry.create("counter");     // nullptr agar naam nahi hai
//      c->mount();
//      std::string html = nova::Live::renderComponentHtml(*c);
//
//  HandleUpdate() ke 4-arg version ko ek global registry chahiye hoti hai:
//      nova::Live::LiveRegistry::instance()
//  Startup par usme apne components add kar do.
// ============================================================

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <nova/Live/Component.hpp>

namespace nova {
namespace Live {

class LiveRegistry {
public:
    using Factory = std::function<std::shared_ptr<Component>()>;

    LiveRegistry() = default;

    // process-wide registry (handleUpdate ise use karta hai).
    static LiveRegistry& instance();

    // ek hi naam se dobara add karo to factory replace ho jaata hai.
    void add(const std::string& name, Factory factory);

    // naya component, ya nullptr agar naam registered nahi hai
    // (kabhi throw nahi karta).
    std::shared_ptr<Component> create(const std::string& name) const;

    // create() jaisa hi, par naam na milne par LiveError throw karta hai.
    std::shared_ptr<Component> createOrThrow(const std::string& name) const;

    bool has(const std::string& name) const;

    // registered naam, sorted.
    std::vector<std::string> names() const;

    // ek naam hatao (true = hata).
    bool remove(const std::string& name);

    void clear();
    std::size_t size() const;

private:
    std::map<std::string, Factory> factories_;
};

} // namespace Live
} // namespace nova
