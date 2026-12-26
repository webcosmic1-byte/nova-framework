// ============================================================
//  examples/wildcard_example.cpp — nova::Wildcard (glob match)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_wildcard_example
//      ./build/example_wildcard_example
// ============================================================

#include <nova/String/Wildcard.hpp>

#include <iostream>

int main()
{
    // * = koi bhi characters (khali bhi), ? = ek character
    const nova::Wildcard header("*.hpp");
    std::cout << "*.hpp matches Str.hpp : " << (header.matches("Str.hpp") ? "yes" : "no") << "\n";
    std::cout << "*.hpp matches main.cpp: " << (header.matches("main.cpp") ? "yes" : "no") << "\n";

    std::cout << "route/? matches route/1: " << (nova::Wildcard("route/?").matches("route/1") ? "yes" : "no") << "\n";
    std::cout << "route/? matches route/12: " << (nova::Wildcard("route/?").matches("route/12") ? "yes" : "no") << "\n";

    // one-shot static helpers
    std::cout << "match(*.log, app.log) = " << (nova::Wildcard::match("*.log", "app.log") ? "yes" : "no") << "\n";

    // case ignore
    std::cout << "*.HPP ~ str.hpp: "
              << (nova::Wildcard("*.HPP").matchesIgnoreCase("str.hpp") ? "yes" : "no") << "\n";

    // ek list me se filter karna (jaise file names)
    const char* files[] = {"main.cpp", "math.hpp", "notes.txt", "README.md", "test.cpp"};
    std::cout << "cpp files:";
    for (const char* name : files) {
        if (nova::Wildcard("*.cpp").matches(name)) std::cout << " " << name;
    }
    std::cout << "\n";

    return 0;
}
