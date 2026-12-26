// ============================================================
//  examples/regex_example.cpp — nova::Regex (match, groups, replace)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_regex_example
//      ./build/example_regex_example
// ============================================================

#include <nova/Regex.hpp>

#include <iostream>

int main()
{
    // ---- match + groups ----
    const nova::Regex dateRe("(\\d{4})-(\\d{2})-(\\d{2})");
    std::cout << "ok        = " << (dateRe.ok() ? "yes" : "no") << "\n";
    std::cout << "matches   = " << (dateRe.matches("2026-12-25") ? "yes" : "no") << "\n";
    std::cout << "contains  = " << (dateRe.contains("date: 2026-12-25!") ? "yes" : "no") << "\n";

    const nova::RegexMatch m = dateRe.find("date: 2026-12-25!");
    std::cout << "match     = " << m.text() << "\n";        // "2026-12-25"
    std::cout << "year      = " << m.group(1) << "\n";      // "2026"
    std::cout << "month     = " << m.group(2) << "\n";      // "12"
    std::cout << "day       = " << m.group(3) << "\n";      // "25"
    std::cout << "position  = " << m.position << " length = " << m.length << "\n";

    // ---- replace ----
    std::cout << "replace   = " << dateRe.replace("2026-12-25", "$3/$2/$1") << "\n";   // 25/12/2026
    std::cout << "replace1st= " << dateRe.replaceFirst("2026-12-25 and 2027-01-02", "X") << "\n";

    // ---- findAll ----
    const std::vector<nova::RegexMatch> all = dateRe.findAll("2026-12-25 and 2027-01-02");
    std::cout << "found     = " << all.size() << "\n";
    for (const nova::RegexMatch& mm : all) std::cout << "  " << mm.text() << "\n";

    // ---- split ----
    const nova::Regex comma(",");
    std::cout << "split size= " << comma.split("a,b,c").size() << "\n";

    // ---- ignore case ----
    const nova::Regex hello("hello", true);
    std::cout << "ignoreCase= " << (hello.contains("HELLO World") ? "yes" : "no") << "\n";

    // ---- one-shot helpers ----
    std::cout << "test()    = " << (nova::Regex::test("\\d+", "abc123") ? "yes" : "no") << "\n";
    std::cout << "escape()  = " << nova::Regex::escape("a.b*c") << "\n";

    // ---- galat pattern: throw nahi hota ----
    const nova::Regex bad("(");
    std::cout << "bad ok    = " << (bad.ok() ? "yes" : "no") << "\n";
    std::cout << "bad error = " << bad.error() << "\n";

    return 0;
}
