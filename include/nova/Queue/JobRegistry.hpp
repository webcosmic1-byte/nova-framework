#pragma once

#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <nova/Json/Json.hpp>

namespace nova {

// ============================================================
//  nova::JobRegistry — job ke naam ka handler (name -> function)
//
//      nova::JobRegistry registry;
//      registry.on("mail.send", [](const nova::Json& payload) {
//          // yahan mail bhejo; throw karo to job fail (retry)
//      });
//
//      registry.handle("mail.send", payload);   // false = handler nahi hai
// ============================================================
class JobRegistry {
public:
    using Handler = std::function<void(const Json&)>;

    JobRegistry() = default;

    // handler register karo (wahi naam dobara -> purana replace)
    void on(const std::string& name, Handler handler);

    bool has(const std::string& name) const;
    bool forget(const std::string& name);           // true = tha aur hata
    void clear();

    std::vector<std::string> names() const;
    std::size_t size() const;

    // naam ka handler; nahi hai to khaali function
    Handler find(const std::string& name) const;

    // handler chalao. false = us naam ka handler hi nahi hai.
    bool handle(const std::string& name, const Json& payload) const;

private:
    mutable std::mutex mutex_;
    std::map<std::string, Handler> handlers_;
};

} // namespace nova
