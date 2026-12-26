// ============================================================
//  examples/version_example.cpp — nova::Version (semver 2.0.0)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_version_example
//      ./build/example_version_example
// ============================================================

#include <nova/Version.hpp>

#include <iostream>

int main()
{
    // ---- parse ----
    const nova::Version v("1.2.3-beta.1+build.5");
    std::cout << "text   = " << v.toString() << "\n";
    std::cout << "core   = " << v.toCoreString() << "\n";
    std::cout << "major=" << v.major() << " minor=" << v.minor() << " patch=" << v.patch() << "\n";
    std::cout << "pre    = " << v.prereleaseString() << " build=" << v.buildString() << "\n";
    std::cout << "stable = " << (v.isStable() ? "yes" : "no") << "\n";

    // ---- bump ----
    const nova::Version base("1.2.3");
    std::cout << "bumpMajor = " << base.bumpMajor().toString() << "\n";   // 2.0.0
    std::cout << "bumpMinor = " << base.bumpMinor().toString() << "\n";   // 1.3.0
    std::cout << "bumpPatch = " << base.bumpPatch().toString() << "\n";   // 1.2.4

    // ---- compare (semver section 11) ----
    const nova::Version a("1.0.0-alpha");
    const nova::Version b("1.0.0-alpha.1");
    const nova::Version c("1.0.0-beta");
    const nova::Version d("1.0.0");
    std::cout << "alpha < alpha.1: " << (a < b ? "yes" : "no") << "\n";
    std::cout << "alpha.1 < beta:  " << (b < c ? "yes" : "no") << "\n";
    std::cout << "beta < 1.0.0:    " << (c < d ? "yes" : "no") << "\n";

    // build metadata comparison me nahi aata
    std::cout << "1.0.0+a == 1.0.0+b: "
              << (nova::Version("1.0.0+a") == nova::Version("1.0.0+b") ? "yes" : "no") << "\n";
    std::cout << "equalsExact: "
              << (nova::Version("1.0.0+a").equalsExact(nova::Version("1.0.0+b")) ? "yes" : "no") << "\n";

    // ---- ranges ----
    const nova::Version cur("1.4.2");
    std::cout << "satisfiesCaret(1.2.0): " << (cur.satisfiesCaret(nova::Version("1.2.0")) ? "yes" : "no") << "\n";
    std::cout << "satisfiesTilde(1.4.0): " << (cur.satisfiesTilde(nova::Version("1.4.0")) ? "yes" : "no") << "\n";

    // ---- tryParse / isValid ----
    nova::Version out;
    std::cout << "tryParse(2.0.0) = " << (nova::Version::tryParse("2.0.0", out) ? out.toString() : "fail") << "\n";
    std::cout << "isValid(nope)   = " << (nova::Version::isValid("nope") ? "yes" : "no") << "\n";

    // ---- library version ----
    std::cout << "nova library = " << nova::Version::libraryString() << "\n";
    std::cout << "macros       = " << NOVA_VERSION_STRING << "\n";

    // ---- galat text -> VersionError ----
    try {
        nova::Version bad("1.2");
    } catch (const nova::VersionError& e) {
        std::cout << "bad version: " << e.what() << "\n";
    }

    return 0;
}
