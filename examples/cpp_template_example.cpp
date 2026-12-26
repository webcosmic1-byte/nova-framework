// ============================================================
//  examples/cpp_template_example.cpp — nova::CppTemplate (@cpp blocks)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_cpp_template_example
//      ./build/example_cpp_template_example
// ============================================================

#include <nova/View/CppTemplate.hpp>

#include <iostream>

int main()
{
    // HTML ke beech @cpp{ ... } block -> build ke waqt C++ source
    const std::string source =
        "<h1>{{ $title }}</h1>\n"
        "<ul>\n"
        "@cpp{\n"
        "    for (const auto& item : data[\"items\"].getArray()) {\n"
        "        out += \"<li>\" + esc(str(item)) + \"</li>\";\n"
        "    }\n"
        "}\n"
        "</ul>\n";

    std::cout << "hasCppBlocks  = " << (nova::CppTemplate::hasCppBlocks(source) ? "yes" : "no") << "\n";
    std::cout << "cppBlockCount = " << nova::CppTemplate::cppBlockCount(source) << "\n";

    std::string error;
    std::cout << "validate      = " << (nova::CppTemplate::validate(source, &error) ? "ok" : error) << "\n";

    // options: function ka naam, namespace, source ka naam
    nova::CppTemplateOptions options;
    options.functionName = "render";
    options.namespaceName = "pages";
    options.sourceName = "home.nova";

    const std::string code = nova::CppTemplate::compileToCpp(source, options);
    std::cout << "---- generated C++ (pehli 20 lines) ----\n";
    std::size_t pos = 0;
    for (int i = 0; i < 20 && pos != std::string::npos; ++i) {
        const std::size_t end = code.find('\n', pos);
        std::cout << code.substr(pos, end == std::string::npos ? std::string::npos : end - pos) << "\n";
        pos = (end == std::string::npos) ? std::string::npos : end + 1;
    }

    // helpers
    std::cout << "namespaceFromPath = " << nova::CppTemplate::namespaceFromPath("views/home.html") << "\n";
    std::cout << "cppStringLiteral  = " << nova::CppTemplate::cppStringLiteral("a\"b") << "\n";

    return 0;
}
