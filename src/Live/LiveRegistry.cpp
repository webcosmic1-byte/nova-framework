// ============================================================
//  nova::Live::LiveRegistry — naam -> factory ka chhota map
// ============================================================

#include <nova/Live/LiveRegistry.hpp>

#include <utility>

namespace nova {
namespace Live {

LiveRegistry& LiveRegistry::instance()
{
    // function-local static: C++17 me init thread-safe hai
    static LiveRegistry registry;
    return registry;
}

void LiveRegistry::add(const std::string& name, Factory factory)
{
    if (name.empty()) throw LiveError("nova::Live::LiveRegistry::add: khaali naam");
    factories_[name] = std::move(factory);
}

std::shared_ptr<Component> LiveRegistry::create(const std::string& name) const
{
    std::map<std::string, Factory>::const_iterator it = factories_.find(name);
    if (it == factories_.end() || !it->second) return nullptr;
    return it->second();
}

std::shared_ptr<Component> LiveRegistry::createOrThrow(const std::string& name) const
{
    std::shared_ptr<Component> component = create(name);
    if (!component) {
        throw LiveError("nova::Live::LiveRegistry: component [" + name + "] registered nahi hai");
    }
    return component;
}

bool LiveRegistry::has(const std::string& name) const
{
    return factories_.find(name) != factories_.end();
}

std::vector<std::string> LiveRegistry::names() const
{
    std::vector<std::string> out;
    for (std::map<std::string, Factory>::const_iterator it = factories_.begin();
         it != factories_.end(); ++it) {
        out.push_back(it->first);
    }
    return out;
}

bool LiveRegistry::remove(const std::string& name)
{
    return factories_.erase(name) > 0;
}

void LiveRegistry::clear()
{
    factories_.clear();
}

std::size_t LiveRegistry::size() const
{
    return factories_.size();
}

} // namespace Live
} // namespace nova
