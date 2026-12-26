// ============================================================
//  examples/math_example.cpp — nova::Math (fluent calculator)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_math_example
//      ./build/example_math_example
// ============================================================

#include <nova/Math.hpp>

#include <iostream>

int main()
{
    // chaining: har method value badalke Math& wapas deta hai
    const double x = nova::Math(10).add(5).multiply(2).sqrt().get();
    std::cout << "sqrt((10 + 5) * 2) = " << x << "\n";

    // set / get / reset
    nova::Math m(16);
    m.sqrt().add(2).multiply(3);
    std::cout << "(sqrt(16) + 2) * 3 = " << m.get() << "\n";     // 18
    m.reset(2.5);
    std::cout << "reset -> " << m.get() << "\n";

    // rounding, clamping, interpolation
    std::cout << "3.14159 roundTo(2) = " << nova::Math(3.14159).roundTo(2).get() << "\n";
    std::cout << "150 clamp(0, 100)  = " << nova::Math(150).clamp(0, 100).get() << "\n";
    std::cout << "0.25 lerp(1, 0.5)  = " << nova::Math(0.25).lerp(1.0, 0.5).get() << "\n";

    // checks: 1.0 = true, 0.0 = false
    std::cout << "37 prime? " << (nova::Math(37).isPrime().get() != 0.0 ? "yes" : "no") << "\n";
    std::cout << "7 even?   " << (nova::Math(7).isEven().get() != 0.0 ? "yes" : "no") << "\n";

    // percentages
    std::cout << "10% of 250      = " << nova::Math(250).percent(10).get() << "\n";   // 25
    std::cout << "250 is 25% of?  = " << nova::Math(250).percentageOf(1000).get() << "\n"; // 25
    std::cout << "increase by 20% = " << nova::Math(100).increase(20).get() << "\n";  // 120

    // small stats helpers
    std::cout << "average(10, 20) = " << nova::Math(10).average(20).get() << "\n";     // 15
    std::cout << "sum(1..4)       = " << nova::Math(1).sum(2).sum(3).sum(4).get() << "\n";

    // angles, logs, easing
    std::cout << "sin(90 deg) = " << nova::Math(90).sinDeg().get() << "\n";
    std::cout << "log10(1000) = " << nova::Math(1000).log10().get() << "\n";
    std::cout << "easeInOut(0.5) = " << nova::Math(0.5).easeInOut(0.5).get() << "\n";

    return 0;
}
