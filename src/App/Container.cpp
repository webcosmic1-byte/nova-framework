// ============================================================
//  nova::Container — jo template nahi hai wo hissa yahan
//  (resolve, scope cache, circular dependency detection)
// ============================================================

#include <nova/Container.hpp>

namespace nova {

Container::ResolveGuard::ResolveGuard(Container& o, const void* k, const char* name)
    : owner(o), key(k)
{
    for (const void* active : owner.resolving_) {
        if (active == key) {
            throw ContainerError(std::string("nova::Container: circular dependency detected while resolving ") +
                                 (name == nullptr ? "?" : name));
        }
    }
    owner.resolving_.push_back(key);
}

Container::ResolveGuard::~ResolveGuard()
{
    if (!owner.resolving_.empty() && owner.resolving_.back() == key) {
        owner.resolving_.pop_back();
    }
}

std::shared_ptr<void> Container::resolveBound(const void* key, Binding& binding, const char* name)
{
    // NOTE: factory ke andar naye bindings register ho sakte hain, aur unordered_map
    // ka rehash `binding` reference ko invalid kar deta hai. Isliye factory call ke
    // baad binding ko key se dobara dhoondte hain, purane reference ko chhoote nahi.
    if (binding.scope == Scope::Singleton) {
        if (binding.cached) {
            return binding.cached;
        }
        ResolveGuard guard(*this, key, name);
        std::shared_ptr<void> built = binding.factory(*this);
        auto again = bindings_.find(key);
        if (again != bindings_.end()) {
            again->second.cached = built;
        }
        return built;
    }

    if (binding.scope == Scope::Scoped) {
        auto hit = scopedCache_.find(key);
        if (hit != scopedCache_.end()) {
            return hit->second;
        }
        ResolveGuard guard(*this, key, name);
        std::shared_ptr<void> built = binding.factory(*this);
        scopedCache_[key] = built;
        return built;
    }

    ResolveGuard guard(*this, key, name);
    return binding.factory(*this);
}

} // namespace nova
