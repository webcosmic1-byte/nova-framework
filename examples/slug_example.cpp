// ============================================================
//  examples/slug_example.cpp — nova::Slug (URL friendly text)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_slug_example
//      ./build/example_slug_example
// ============================================================

#include <nova/String/Slug.hpp>

#include <iostream>

int main()
{
    std::cout << nova::Slug("Hello, World! 2026").get() << "\n";      // "hello-world-2026"
    std::cout << nova::Slug("  Nova   Framework  ").get() << "\n";    // "nova-framework"
    std::cout << nova::Slug::make("Hello, World!", '_') << "\n";      // "hello_world"
    std::cout << nova::Slug("C++ Web Framework").toString() << "\n";  // "c-web-framework"

    // separator badalna
    nova::Slug s;
    s.set("My Blog Post Title", '-');
    std::cout << s.get() << "\n";

    // note: sirf ASCII letters/digits rehte hain
    std::cout << "cafe -> " << nova::Slug::make("café") << "\n";

    // blog title se URL banane ka chhota use
    const std::string title = "Nova 0.2.0 Released: JSON, Files & Views!";
    std::cout << "url: /blog/" << nova::Slug::make(title) << "\n";

    return 0;
}
