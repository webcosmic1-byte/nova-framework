// ============================================================
//  examples/template_example.cpp — nova::Template (Blade-style)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_template_example
//      ./build/example_template_example
// ============================================================

#include <nova/File/FileSystem.hpp>
#include <nova/View/Template.hpp>

#include <iostream>

int main()
{
    nova::Template tpl;

    const nova::Json data = nova::Json::object({
        {"title", "Nova"},
        {"items", nova::Json::array({"http", "json", "views"})},
        {"count", 3},
        {"html", "<b>bold</b>"}
    });

    // ---- inline template ----
    const std::string source =
        "<h1>{{ $title }}</h1>\n"
        "@if($count > 2)\n"
        "  <p>items: {{ count($items) }}</p>\n"
        "@else\n"
        "  <p>kam items</p>\n"
        "@endif\n"
        "<ul>\n"
        "@foreach($items as $item)\n"
        "  <li>{{ $loop.index }}: {{ $item }}</li>\n"
        "@endforeach\n"
        "</ul>\n"
        "<p>{{ $html }}</p>\n"
        "<p>{!! $html !!}</p>\n"
        "{{-- ye comment render nahi hoga --}}";

    std::cout << tpl.render(source, data);

    // ---- escape ----
    std::cout << "escaped: " << nova::Template::escape("<b>hi</b>") << "\n";

    // ---- file se: views/home.nova ----
    const std::string dir = "nova_view_example";
    nova::FileSystem::createDirectories(dir);
    nova::FileSystem::writeAll(dir + "/home.nova", "<h1>{{ $title }}</h1>");

    nova::Template fileTpl(dir);
    std::cout << "named: " << fileTpl.renderNamed("home", nova::Json::object({{"title", "Home"}})) << "\n";
    std::cout << "exists: " << (fileTpl.exists("home") ? "yes" : "no") << "\n";

    // ---- template me C++ helper ----
    nova::Template::helper("price", [](const std::vector<nova::Json>& args) {
        const double amount = args.empty() ? 0.0 : args[0].toDouble();
        return nova::Json("Rs " + std::to_string(static_cast<int>(amount)));
    });
    std::cout << "helper: " << tpl.render("<p>{{ price(250) }}</p>", nova::Json::object()) << "\n";
    nova::Template::clearHelpers();

    // ---- expression bahar se ----
    std::cout << "evaluate: " << nova::Template::evaluateText("$title", data) << "\n";

    nova::FileSystem::removeAll(dir);
    return 0;
}
