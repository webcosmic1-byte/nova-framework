// ============================================================
//  nova::Game physics + pathfinding — chhota example
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_game_physics_example
// ============================================================

#include <nova/Game.hpp>

#include <iostream>
#include <string>

int main()
{
    // ---- Physics: gravity + zameen ----
    nova::PhysicsWorld world;
    world.addStaticBox(nova::Vec2(0.0f, -1.0f), nova::Vec2(10.0f, 1.0f));   // zameen (top y = 0)

    nova::Body& ball = world.addCircle(nova::Vec2(0.0f, 5.0f), 0.5f, 1.0f);
    ball.restitution = 0.6f;

    std::cout << "Start         : ball y=" << ball.position.y << "\n";
    for (int i = 0; i < 60; ++i) { world.step(1.0f / 60.0f); }
    std::cout << "After 1s      : ball y=" << ball.position.y
              << " vy=" << ball.velocity.y << "\n";

    for (int i = 0; i < 300; ++i) { world.step(1.0f / 60.0f); }
    std::cout << "After 6s      : ball y=" << ball.position.y
              << " vy=" << ball.velocity.y << "\n";
    std::cout << "Contacts      : " << world.contacts().size() << "\n";

    // ---- Physics: do circles ka takraav ----
    nova::PhysicsWorld pool;
    pool.gravity = nova::Vec2::zero();
    nova::Body& a = pool.addCircle(nova::Vec2(0.0f, 0.0f), 1.0f, 1.0f);
    nova::Body& b = pool.addCircle(nova::Vec2(1.5f, 0.0f), 1.0f, 1.0f);
    a.restitution = 1.0f;
    b.restitution = 1.0f;
    a.velocity = nova::Vec2(2.0f, 0.0f);
    pool.step(0.1f);
    std::cout << "Pool          : a.vx=" << a.velocity.x << " b.vx=" << b.velocity.x << "\n";

    // ---- Swept collision (tez cheez) ----
    const nova::SweepHit sweep = nova::Physics::sweepCircleBox(
            nova::Vec2(0.0f, 0.0f), 0.5f, nova::Vec2(10.0f, 0.0f),
            nova::Vec2(5.0f, 0.0f), nova::Vec2(1.0f, 1.0f), nova::Vec2::zero(), 1.0f);
    std::cout << "Sweep         : hit=" << (sweep.hit ? "yes" : "no")
              << " time=" << sweep.time << " normal=" << sweep.normal.toString() << "\n";

    // ---- Raycast ----
    nova::RaycastHit hit;
    if (world.raycast(nova::Vec2(0.0f, 5.0f), nova::Vec2(0.0f, -1.0f), 20.0f, hit)) {
        std::cout << "Raycast       : body " << hit.body << " at distance " << hit.distance
                  << " normal " << hit.normal.toString() << "\n";
    }

    // ---- Pathfinding ----
    const nova::NavGrid grid = nova::NavGrid::fromRows({
        ".......",
        "..###..",
        ".......",
    });

    const nova::PathResult path = nova::astar(grid, nova::GridPos{0, 0}, nova::GridPos{6, 2});
    std::cout << "A* path       : found=" << (path.found ? "yes" : "no")
              << " steps=" << path.path.size() << " cost=" << path.cost
              << " expanded=" << path.expanded << "\n";

    const std::vector<nova::GridPos> smooth = nova::smoothPath(grid, path.path);
    std::cout << "Smoothed      : " << smooth.size() << " points, length "
              << nova::pathLength(smooth) << "\n";
    for (const nova::GridPos& p : smooth) {
        std::cout << "  (" << p.x << ", " << p.y << ")\n";
    }

    const nova::PathOptions diagonal;
    nova::PathOptions diagOptions = diagonal;
    diagOptions.diagonal = true;
    const nova::PathResult diag = nova::astar(grid, nova::GridPos{0, 0}, nova::GridPos{6, 2}, diagOptions);
    std::cout << "A* diagonal   : cost=" << diag.cost << " (4-dir " << path.cost << ")\n";

    std::cout << "Line of sight : " << (nova::lineOfSight(grid, nova::GridPos{0, 0}, nova::GridPos{6, 0}) ? "yes" : "no")
              << " / blocked: " << (nova::lineOfSight(grid, nova::GridPos{0, 1}, nova::GridPos{6, 1}) ? "yes" : "no") << "\n";
    std::cout << "Reachable     : " << nova::reachable(grid, nova::GridPos{0, 0}).size()
              << " tiles\n";
    return 0;
}
