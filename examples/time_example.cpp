// ============================================================
//  nova::Time — chhota example (Duration, Timer, Clock, Timezone)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_time_example
// ============================================================

#include <nova/Time.hpp>

#include <iostream>

int main()
{
    // ---- Duration ----
    const nova::Duration d = nova::Duration::seconds(90);
    std::cout << "Duration      : " << d.toString() << " = " << d.toMinutes() << " minutes\n";
    std::cout << "parse('1h 30m'): " << nova::Duration::parse("1h 30m").toString() << "\n";

    // ---- Timer ----
    nova::Timer timer;
    nova::Duration::seconds(0);   // (bas demo)
    std::cout << "Timer         : " << timer.elapsedMillis() << " ms\n";

    // ---- Clock ----
    nova::Clock real;
    std::cout << "Clock now     : " << real.nowMillis() << " (epoch ms)\n";

    nova::Clock mock(true);
    mock.advance(1000);
    std::cout << "Mock clock    : " << mock.nowMillis() << " ms\n";

    // ---- Timezone ----
    const nova::Timezone ist = nova::Timezone::fixed(330, "IST");
    std::cout << "IST offset    : " << ist.offsetSeconds(0) << " seconds\n";

    try {
        const nova::Timezone iana = nova::Timezone::iana("Asia/Kolkata");
        std::cout << "IANA offset   : " << iana.offsetSeconds(1700000000) << " seconds\n";
    } catch (const std::exception& e) {
        std::cout << "IANA          : " << e.what() << "\n";
    }

    return 0;
}
