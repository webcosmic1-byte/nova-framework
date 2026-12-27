// ============================================================
//  nova::Argv — chhota example
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_argv_example serve --port 9000 --verbose
// ============================================================

#include <nova/Argv.hpp>

#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv)
{
    // demo ke liye: agar koi args nahi diye to kuch fake args le lo
    nova::Argv args = (argc > 1) ? nova::Argv(argc, argv)
                                 : nova::Argv(std::vector<std::string>{"app", "serve", "--port", "9000", "--verbose"});

    std::cout << "program   : " << args.program() << "\n";
    std::cout << "command   : " << args.command() << "\n";
    std::cout << "port      : " << args.value("port", "8080") << "\n";
    std::cout << "verbose   : " << (args.has("verbose") ? "true" : "false") << "\n";
    std::cout << "positional: " << args.positional().size() << "\n";
    return 0;
}
