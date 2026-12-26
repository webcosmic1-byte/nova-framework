// ============================================================
//  examples/view_example.cpp — nova::View (template + data)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_view_example
//      ./build/example_view_example
// ============================================================

#include <nova/File/FileSystem.hpp>
#include <nova/View/View.hpp>

#include <iostream>

int main()
{
    const std::string dir = "nova_view_example";
    nova::FileSystem::createDirectories(dir);
    nova::FileSystem::writeAll(dir + "/page.nova",
        "<html><body>"
        "<h1>{{ $title }}</h1>"
        "<p>app: {{ $appName }}</p>"
        "<ul>@foreach($items as $item)<li>{{ $item }}</li>@endforeach</ul>"
        "</body></html>");

    nova::View::setPath(dir);
    nova::View::share("appName", "Nova Demo");        // har view me milega

    nova::View page("page");                          // views/page.nova
    page.with("title", "Hello").with("items", nova::Json::array({"a", "b"}));

    std::cout << page.render() << "\n";
    std::cout << "has title = " << (page.has("title") ? "yes" : "no") << "\n";
    std::cout << "dataCount = " << page.dataCount() << "\n";

    // route handler ke liye response (text/html, 200)
    const nova::Http::Response res = page.toResponse();
    std::cout << "status = " << res.status() << " type = " << res.contentType() << "\n";

    // one-shot helper: res = nova::view("page", {{"title", "Hi"}});
    const nova::Http::Response quick = nova::view("page", {{"title", "Quick"}});
    std::cout << "quick body: " << quick.body() << "\n";

    // View::make + clearData + without
    std::cout << "make: " << nova::View::make("page", {{"title", "X"}}).render() << "\n";

    nova::View::reset();
    nova::FileSystem::removeAll(dir);
    return 0;
}
