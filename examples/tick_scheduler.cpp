// ============================================================
//  nova::TickScheduler — chhota example
//  ek 0.5 s "spawn", ek 1 s "save", ek everyFrame counter — kuch ticks print
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_tick_scheduler
// ============================================================

#include <nova/TickScheduler.hpp>

#include <iostream>

int main()
{
    nova::TickScheduler scheduler;

    // har 0.5 second: dushman spawn
    int spawned = 0;
    scheduler.every(0.5, [&spawned] {
        ++spawned;
        std::cout << "      [task] spawn  -> enemies: " << spawned << "\n";
    }, "spawn");

    // har 1 second: autosave
    int saves = 0;
    scheduler.every(1.0, [&saves] {
        ++saves;
        std::cout << "      [task] save   -> saves: " << saves << "\n";
    }, "save");

    // har frame: player ka position (dt ke saath)
    double distance = 0.0;
    scheduler.everyFrame([&distance](double dt) {
        distance += 2.0 * dt;                     // 2 m/s
    }, "player");

    // 3 second baad ek one-shot
    scheduler.after(3.0, [] {
        std::cout << "      [task] level-end (one-shot)\n";
    }, "level-end");

    std::cout << "60 Hz ke 240 frames chalate hain (4 second, dt = 1/60):\n";
    for (int frame = 0; frame < 240; ++frame) {
        scheduler.tick(1.0 / 60.0);
        if ((frame + 1) % 60 == 0) {
            std::cout << "  frame " << (frame + 1)
                      << "  t=" << scheduler.elapsed() << "s"
                      << "  player=" << distance << "m\n";
        }
    }

    std::cout << "\n" << scheduler.describe() << "\n";

    const nova::TickScheduler::Stats s = scheduler.stats();
    std::cout << "runs=" << s.runs
              << "  missed=" << s.missed
              << "  failed=" << s.failed << "\n";
    return 0;
}
