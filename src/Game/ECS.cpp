// ============================================================
//  nova::World — ECS implementation (non-template part)
// ============================================================

#include <nova/Game/ECS.hpp>

namespace nova {

Entity World::create()
{
    EntityId id = kInvalidEntityId;
    if (!freeIds_.empty()) {
        id = freeIds_.back();
        freeIds_.pop_back();
        slots_[id].alive = true;
        slots_[id].name.clear();
    } else {
        id = static_cast<EntityId>(slots_.size());
        Slot slot;
        slot.alive = true;
        slots_.push_back(std::move(slot));
    }
    return Entity{id, slots_[id].generation};
}

Entity World::create(const std::string& name)
{
    const Entity entity = create();
    setName(entity, name);
    return entity;
}

void World::destroy(Entity entity)
{
    if (!alive(entity)) { return; }

    for (auto& entry : stores_) {
        entry.second->remove(entity.id);
    }

    slots_[entity.id].alive = false;
    slots_[entity.id].name.clear();
    slots_[entity.id].generation += 1;
    freeIds_.push_back(entity.id);
}

bool World::alive(Entity entity) const
{
    if (entity.id >= slots_.size()) { return false; }
    const Slot& slot = slots_[entity.id];
    return slot.alive && slot.generation == entity.generation;
}

std::size_t World::entityCount() const
{
    std::size_t count = 0;
    for (const Slot& slot : slots_) {
        if (slot.alive) { ++count; }
    }
    return count;
}

std::vector<Entity> World::entities() const
{
    std::vector<Entity> result;
    result.reserve(entityCount());
    for (EntityId id = 0; id < static_cast<EntityId>(slots_.size()); ++id) {
        if (slots_[id].alive) { result.push_back(Entity{id, slots_[id].generation}); }
    }
    return result;
}

void World::clear()
{
    slots_.clear();
    freeIds_.clear();
    stores_.clear();
}

const std::string& World::name(Entity entity) const
{
    static const std::string empty;
    if (!alive(entity)) { return empty; }
    return slots_[entity.id].name;
}

void World::setName(Entity entity, const std::string& name)
{
    requireAlive(entity, "setName");
    slots_[entity.id].name = name;
}

Entity World::find(const std::string& name) const
{
    for (EntityId id = 0; id < static_cast<EntityId>(slots_.size()); ++id) {
        if (slots_[id].alive && slots_[id].name == name) {
            return Entity{id, slots_[id].generation};
        }
    }
    return Entity{};
}

int World::addSystem(System system)
{
    SystemEntry entry;
    entry.id = nextSystemId_++;
    entry.system = std::move(system);
    systems_.push_back(std::move(entry));
    return systems_.back().id;
}

bool World::removeSystem(int id)
{
    for (auto it = systems_.begin(); it != systems_.end(); ++it) {
        if (it->id == id) {
            systems_.erase(it);
            return true;
        }
    }
    return false;
}

void World::update(float dt)
{
    // system ke andar system add/remove ho sakta hai — snapshot leke chalo
    const std::vector<SystemEntry> snapshot = systems_;
    for (const SystemEntry& entry : snapshot) {
        if (entry.system) { entry.system(*this, dt); }
    }
}

void World::clearSystems()
{
    systems_.clear();
}

Entity World::entityFromId(EntityId id) const
{
    if (id >= slots_.size() || !slots_[id].alive) { return Entity{}; }
    return Entity{id, slots_[id].generation};
}

void World::requireAlive(Entity entity, const char* where) const
{
    if (!alive(entity)) {
        throw std::invalid_argument(std::string("nova::World::") + where + ": entity is not alive");
    }
}

} // namespace nova
