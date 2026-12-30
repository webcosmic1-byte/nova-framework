#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

namespace nova {

// ============================================================
//  nova::Entity — ECS ka entity handle (id + generation)
//
//  generation isliye hai ki purana handle reuse hokar galat entity ko
//  na pakad le. Purana Entity destroy hone ke baad alive() false deta hai.
// ============================================================
using EntityId = std::uint32_t;
constexpr EntityId kInvalidEntityId = 0xFFFFFFFFu;

struct Entity {
    EntityId id = kInvalidEntityId;
    std::uint32_t generation = 0;

    bool isValid() const { return id != kInvalidEntityId; }
    bool operator==(const Entity& other) const { return id == other.id && generation == other.generation; }
    bool operator!=(const Entity& other) const { return !(*this == other); }
    explicit operator bool() const { return isValid(); }
};

// ============================================================
//  nova::World — ECS: entities, components, systems
//
//  Usage:
//      nova::World world;
//      nova::Entity player = world.create("player");
//
//      struct Position { float x, y; };
//      struct Velocity { float x, y; };
//
//      world.add<Position>(player, {0.0f, 0.0f});
//      world.add<Velocity>(player, {1.0f, 0.0f});
//
//      world.addSystem([](nova::World& w, float dt) {
//          w.each<Position, Velocity>([dt](nova::Entity e, Position& p, Velocity& v) {
//              p.x += v.x * dt;
//              p.y += v.y * dt;
//          });
//      });
//
//      world.update(dt);           // saare systems order me
//      world.view<Position>();     // Position wale entities
//      world.get<Position>(player);   // pointer ya nullptr
//      world.destroy(player);
//
//  Har entity ke components ek type ke andar ek hi baar — dobara add()
//  karne par purana replace ho jaata hai. Dead entity par add() throw karta hai.
// ============================================================
class World {
public:
    using System = std::function<void(World&, float)>;

    World() = default;

    // ---- entities ----
    Entity create();
    Entity create(const std::string& name);
    void destroy(Entity entity);
    bool alive(Entity entity) const;
    std::size_t entityCount() const;
    std::vector<Entity> entities() const;
    void clear();

    // ---- names (optional) ----
    // value return hota hai: slots_ grow karne par reference dangle ho jaata tha
    std::string name(Entity entity) const;
    void setName(Entity entity, const std::string& name);
    Entity find(const std::string& name) const;

    // ---- components ----
    template <typename T, typename... Args>
    T& emplace(Entity entity, Args&&... args);

    template <typename T>
    T& add(Entity entity, T component);

    template <typename T>
    T* get(Entity entity);
    template <typename T>
    const T* get(Entity entity) const;

    template <typename T>
    bool has(Entity entity) const;

    template <typename T>
    bool remove(Entity entity);

    template <typename T>
    std::size_t count() const;

    // ---- queries ----
    template <typename... Ts>
    std::vector<Entity> view() const;

    template <typename... Ts, typename Fn>
    void each(Fn&& fn);

    // ---- systems ----
    int addSystem(System system);        // id return
    bool removeSystem(int id);
    std::size_t systemCount() const { return systems_.size(); }
    void update(float dt);
    void clearSystems();

private:
    struct Slot {
        std::uint32_t generation = 1;
        bool alive = false;
        std::string name;
    };

    struct StoreBase {
        virtual ~StoreBase() = default;
        virtual bool has(EntityId id) const = 0;
        virtual void remove(EntityId id) = 0;
        virtual void clear() = 0;
        virtual std::size_t size() const = 0;
        virtual std::vector<EntityId> ids() const = 0;
    };

    template <typename T>
    struct Store : StoreBase {
        std::unordered_map<EntityId, T> data;

        bool has(EntityId id) const override { return data.find(id) != data.end(); }
        void remove(EntityId id) override { data.erase(id); }
        void clear() override { data.clear(); }
        std::size_t size() const override { return data.size(); }
        std::vector<EntityId> ids() const override
        {
            std::vector<EntityId> out;
            out.reserve(data.size());
            for (const auto& entry : data) { out.push_back(entry.first); }
            return out;
        }
    };

    template <typename T>
    Store<T>& store()
    {
        const std::type_index key(typeid(T));
        auto it = stores_.find(key);
        if (it == stores_.end()) {
            auto created = std::make_unique<Store<T>>();
            Store<T>* raw = created.get();
            stores_.emplace(key, std::move(created));
            return *raw;
        }
        return static_cast<Store<T>&>(*it->second);
    }

    template <typename T>
    const StoreBase* findStore() const
    {
        auto it = stores_.find(std::type_index(typeid(T)));
        return it == stores_.end() ? nullptr : it->second.get();
    }

    template <typename T>
    const Store<T>* findTypedStore() const
    {
        auto it = stores_.find(std::type_index(typeid(T)));
        return it == stores_.end() ? nullptr : static_cast<const Store<T>*>(it->second.get());
    }

    Entity entityFromId(EntityId id) const;
    void requireAlive(Entity entity, const char* where) const;

    // deque: create() ke baad bhi slot ke references/pointers stable rehte hain
    std::deque<Slot> slots_;
    std::vector<EntityId> freeIds_;
    std::unordered_map<std::type_index, std::unique_ptr<StoreBase>> stores_;

    struct SystemEntry {
        int id = 0;
        System system;
    };
    std::vector<SystemEntry> systems_;
    int nextSystemId_ = 1;
};

// ============================================================
//  template part
// ============================================================

template <typename T, typename... Args>
T& World::emplace(Entity entity, Args&&... args)
{
    requireAlive(entity, "emplace");
    Store<T>& storage = store<T>();
    auto it = storage.data.find(entity.id);
    if (it != storage.data.end()) {
        it->second = T(std::forward<Args>(args)...);
        return it->second;
    }
    auto inserted = storage.data.emplace(entity.id, T(std::forward<Args>(args)...));
    return inserted.first->second;
}

template <typename T>
T& World::add(Entity entity, T component)
{
    return emplace<T>(entity, std::move(component));
}

template <typename T>
T* World::get(Entity entity)
{
    if (!alive(entity)) { return nullptr; }
    auto it = stores_.find(std::type_index(typeid(T)));
    if (it == stores_.end()) { return nullptr; }
    Store<T>& storage = static_cast<Store<T>&>(*it->second);
    auto found = storage.data.find(entity.id);
    return found == storage.data.end() ? nullptr : &found->second;
}

template <typename T>
const T* World::get(Entity entity) const
{
    if (!alive(entity)) { return nullptr; }
    const Store<T>* storage = findTypedStore<T>();
    if (storage == nullptr) { return nullptr; }
    auto it = storage->data.find(entity.id);
    return it == storage->data.end() ? nullptr : &it->second;
}

template <typename T>
bool World::has(Entity entity) const
{
    if (!alive(entity)) { return false; }
    const StoreBase* storage = findStore<T>();
    return storage != nullptr && storage->has(entity.id);
}

template <typename T>
bool World::remove(Entity entity)
{
    if (!alive(entity)) { return false; }
    const StoreBase* storage = findStore<T>();
    if (storage == nullptr) { return false; }
    if (!storage->has(entity.id)) { return false; }
    stores_.at(std::type_index(typeid(T)))->remove(entity.id);
    return true;
}

template <typename T>
std::size_t World::count() const
{
    const StoreBase* storage = findStore<T>();
    return storage == nullptr ? 0 : storage->size();
}

template <typename... Ts>
std::vector<Entity> World::view() const
{
    static_assert(sizeof...(Ts) > 0, "World::view: kam se kam ek component type do");

    std::vector<Entity> result;
    const StoreBase* stores[] = {findStore<Ts>()...};
    for (const StoreBase* storage : stores) {
        if (storage == nullptr) { return result; }   // koi store hi nahi -> koi match nahi
    }

    const StoreBase* smallest = stores[0];
    for (const StoreBase* storage : stores) {
        if (storage->size() < smallest->size()) { smallest = storage; }
    }

    for (EntityId id : smallest->ids()) {
        bool all = true;
        for (const StoreBase* storage : stores) {
            if (!storage->has(id)) { all = false; break; }
        }
        if (all) { result.push_back(entityFromId(id)); }
    }
    return result;
}

template <typename... Ts, typename Fn>
void World::each(Fn&& fn)
{
    static_assert(sizeof...(Ts) > 0, "World::each: kam se kam ek component type do");
    const std::vector<Entity> matches = view<Ts...>();
    for (const Entity entity : matches) {
        // callback pichhle entity ko destroy kar sakta hai -> snapshot ke baad
        // wale entities ke components gayab ho jaate hain aur get<T>() nullptr
        // deta hai. Isliye pehle check karo ki sab pointers zinda hain.
        if (((get<Ts>(entity) == nullptr) || ...)) continue;
        fn(entity, *get<Ts>(entity)...);
    }
}

} // namespace nova
