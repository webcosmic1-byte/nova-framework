// ============================================================
//  examples/path_example.cpp — nova::Path
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_path_example
//      ./build/example_path_example
// ============================================================

#include <nova/String/Path.hpp>

#include <iostream>

int main()
{
    nova::Path p("src/../src/String/Str.cpp");

    std::cout << "raw          : " << p.get() << "\n";
    std::cout << "fileName     : " << p.fileName() << "\n";   // "Str.cpp"
    std::cout << "stem         : " << p.stem() << "\n";       // "Str"
    std::cout << "extension    : " << p.extension() << "\n";  // ".cpp"
    std::cout << "parent       : " << p.parent().get() << "\n";
    std::cout << "normalize    : " << p.normalize().get() << "\n";  // "src/String/Str.cpp"
    std::cout << "isAbsolute   : " << (p.isAbsolute() ? "yes" : "no") << "\n";
    std::cout << "hasExtension : " << (p.hasExtension() ? "yes" : "no") << "\n";

    // join / append
    nova::Path dir("build");
    dir.append("logs").append("app.log");
    std::cout << "append       : " << dir.get() << "\n";

    std::cout << "join         : " << nova::Path::join("src", "main.cpp").get() << "\n";

    // windows style path bhi chalta hai (constructor '\' ko '/' karta hai)
    nova::Path win("C:\\Users\\nova\\notes.txt");
    std::cout << "windows path : " << win.get() << "\n";
    std::cout << "win fileName : " << win.fileName() << "\n";

    // extension badlo / hatao
    nova::Path src("main.cpp");
    src.withExtension(".hpp");
    std::cout << "withExtension: " << src.get() << "\n";
    src.stripExtension();
    std::cout << "stripExt     : " << src.get() << "\n";

    // components
    nova::Path c("a/b/c.txt");
    std::cout << "components   :";
    for (const std::string& part : c.components()) std::cout << " [" << part << "]";
    std::cout << "\n";

    return 0;
}
