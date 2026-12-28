// ============================================================
//  nova::World (ECS) self-check — entity, component, system
// ============================================================

#include <nova/Test.hpp>
#include <nova/Game.hpp>

#include <string>
#include <vector>

using namespace nova;

namespace {

struct Position {
    float x = 0.0f;
    float y = 0.0f;
};

struct Velocity {
    float x = 0.0f;
    float y = 0.0f;
    Velocity() = default;
    Velocity(float xValue, float yValue) : x(xValue), y(yValue) {}
};

struct Health {
    int value = 100;
};

} // namespace

NOVA_TEST_MAIN("nova::World (ECS)")

    // ---- create / alive / destroy ----
    {
        World world;
        NOVA_CHECK_EQ(world.entityCount(), 0);

        const Entity a = world.create();
        const Entity b = world.create("hero");

        NOVA_CHECK_TRUE(a.isValid());
        NOVA_CHECK_TRUE(world.alive(a));
        NOVA_CHECK_TRUE(world.alive(b));
        NOVA_CHECK_EQ(world.entityCount(), 2);
        NOVA_CHECK_STR_EQ(world.name(b), "hero");
        NOVA_CHECK_TRUE(world.find("hero") == b);
        NOVA_CHECK_FALSE(world.find("nobody").isValid());

        world.destroy(a);
        NOVA_CHECK_FALSE(world.alive(a));
        NOVA_CHECK_EQ(world.entityCount(), 1);
        NOVA_CHECK_FALSE(world.alive(Entity{}));

        // destroy dobara — kuch nahi bigadta
        world.destroy(a);
        NOVA_CHECK_EQ(world.entityCount(), 1);

        // naya entity purana slot le leta hai, par generation alag hoti hai
        const Entity c = world.create();
        NOVA_CHECK_TRUE(world.alive(c));
        NOVA_CHECK_TRUE(c != a);
        NOVA_CHECK_FALSE(world.alive(a));
        NOVA_CHECK_EQ(c.id, a.id);
        NOVA_CHECK_NE(c.generation, a.generation);
    }

    // ---- components: add / get / has / remove ----
    {
        World world;
        const Entity e = world.create();

        NOVA_CHECK_FALSE(world.has<Position>(e));
        NOVA_CHECK_TRUE(world.get<Position>(e) == nullptr);

        world.add<Position>(e, Position{3.0f, 4.0f});
        NOVA_CHECK_TRUE(world.has<Position>(e));
        NOVA_CHECK_EQ(world.count<Position>(), 1);
        NOVA_CHECK_NEAR(world.get<Position>(e)->x, 3.0f, 1e-5f);

        // dobara add -> replace
        world.add<Position>(e, Position{10.0f, 20.0f});
        NOVA_CHECK_NEAR(world.get<Position>(e)->x, 10.0f, 1e-5f);
        NOVA_CHECK_EQ(world.count<Position>(), 1);

        // emplace se seedha constructor args
        world.emplace<Velocity>(e, 1.0f, 2.0f);
        NOVA_CHECK_NEAR(world.get<Velocity>(e)->y, 2.0f, 1e-5f);

        NOVA_CHECK_TRUE(world.remove<Velocity>(e));
        NOVA_CHECK_FALSE(world.has<Velocity>(e));
        NOVA_CHECK_FALSE(world.remove<Velocity>(e));

        // destroy -> component bhi hat gaya
        world.destroy(e);
        NOVA_CHECK_EQ(world.count<Position>(), 0);
        NOVA_CHECK_TRUE(world.get<Position>(e) == nullptr);
        NOVA_CHECK_FALSE(world.has<Position>(e));

        // dead entity par add -> throw
        NOVA_CHECK_THROWS(world.add<Position>(e, Position{1.0f, 1.0f}));
    }

    // ---- view / each ----
    {
        World world;
        const Entity moving = world.create();
        const Entity still = world.create();
        const Entity ghost = world.create();

        world.add<Position>(moving, Position{0.0f, 0.0f});
        world.add<Velocity>(moving, Velocity{1.0f, 0.0f});
        world.add<Position>(still, Position{5.0f, 5.0f});
        world.add<Health>(ghost, Health{50});

        NOVA_CHECK_EQ(world.view<Position>().size(), 2u);
        const std::vector<Entity> movers = world.view<Position, Velocity>();
        const std::vector<Entity> withHealth = world.view<Position, Health>();
        NOVA_CHECK_EQ(movers.size(), 1u);
        NOVA_CHECK_EQ(withHealth.size(), 0u);
        NOVA_CHECK_EQ(world.view<Health>().size(), 1u);

        // each: sirf dono components wale entities
        int visited = 0;
        world.each<Position, Velocity>([&](Entity, Position& p, Velocity& v) {
            p.x += v.x * 2.0f;
            ++visited;
        });
        NOVA_CHECK_EQ(visited, 1);
        NOVA_CHECK_NEAR(world.get<Position>(moving)->x, 2.0f, 1e-5f);
        NOVA_CHECK_NEAR(world.get<Position>(still)->x, 5.0f, 1e-5f);

        // ek component wale saare
        int positions = 0;
        world.each<Position>([&](Entity, Position&) { ++positions; });
        NOVA_CHECK_EQ(positions, 2);
    }

    // ---- systems ----
    {
        World world;
        const Entity e = world.create();
        world.add<Position>(e, Position{0.0f, 0.0f});
        world.add<Velocity>(e, Velocity{2.0f, 0.0f});

        std::vector<std::string> order;
        const int first = world.addSystem([&](World& w, float dt) {
            order.push_back("move");
            w.each<Position, Velocity>([dt](Entity, Position& p, Velocity& v) {
                p.x += v.x * dt;
                p.y += v.y * dt;
            });
        });
        world.addSystem([&](World&, float) { order.push_back("late"); });

        NOVA_CHECK_EQ(world.systemCount(), 2u);

        world.update(0.5f);
        NOVA_CHECK_EQ(order.size(), 2u);
        NOVA_CHECK_STR_EQ(order[0], "move");
        NOVA_CHECK_STR_EQ(order[1], "late");
        NOVA_CHECK_NEAR(world.get<Position>(e)->x, 1.0f, 1e-5f);

        world.update(0.5f);
        NOVA_CHECK_NEAR(world.get<Position>(e)->x, 2.0f, 1e-5f);

        NOVA_CHECK_TRUE(world.removeSystem(first));
        NOVA_CHECK_FALSE(world.removeSystem(first));
        NOVA_CHECK_EQ(world.systemCount(), 1u);

        world.update(0.5f);
        NOVA_CHECK_NEAR(world.get<Position>(e)->x, 2.0f, 1e-5f);   // move system hat gaya

        world.clearSystems();
        NOVA_CHECK_EQ(world.systemCount(), 0u);
    }

    // ---- clear ----
    {
        World world;
        const Entity a = world.create("a");
        world.add<Health>(a, Health{10});
        world.create("b");
        NOVA_CHECK_EQ(world.entityCount(), 2);

        world.clear();
        NOVA_CHECK_EQ(world.entityCount(), 0);
        NOVA_CHECK_EQ(world.count<Health>(), 0);
        NOVA_CHECK_FALSE(world.alive(a));
    }

    // ---- entities() ----
    {
        World world;
        const Entity a = world.create();
        const Entity b = world.create();
        const Entity c = world.create();
        world.destroy(b);

        const std::vector<Entity> list = world.entities();
        NOVA_CHECK_EQ(list.size(), 2u);
        NOVA_CHECK_TRUE(list[0] == a);
        NOVA_CHECK_TRUE(list[1] == c);
    }

NOVA_TEST_END()
