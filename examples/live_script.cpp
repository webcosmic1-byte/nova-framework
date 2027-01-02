// ============================================================
//  examples/live_script.cpp - nova::Live::scriptTag() / scriptUrl()
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_live_script
//      ./build/example_live_script
//
//  Ye example dikhata hai ki browser runtime (resources/live.js) ko
//  page me kaise daalte hain:
//      - nova::Live::scriptTag()    -> <script>poora runtime</script>
//      - nova::Live::scriptSrcTag() -> <script src="/live/live.js"></script>
//      - nova::Live::script()       -> poora JS text (apne route se serve karo)
// ============================================================

#include <nova/File/FileSystem.hpp>
#include <nova/Live/Assets.hpp>

#include <iostream>
#include <string>

int main()
{
    // ---- 1. runtime ka size / URL ----
    const std::string js = nova::Live::script();
    std::cout << "runtime bytes = " << js.size() << "\n";
    std::cout << "script url    = " << nova::Live::scriptUrl() << "\n";

    // ---- 2. alag URL se serve karne ka tarika ----
    // (route: GET /live/live.js -> Content-Type: application/javascript -> script())
    nova::Live::setScriptUrl("/assets/live.js");
    std::cout << "custom url    = " << nova::Live::scriptUrl() << "\n";
    std::cout << "src tag       = " << nova::Live::scriptSrcTag() << "\n";
    nova::Live::setScriptUrl("");   // wapas default "/live/live.js"

    // ---- 3. inline script tag (poora runtime andar) ----
    const std::string tag = nova::Live::scriptTag();
    std::cout << "tag bytes     = " << tag.size() << "\n";
    std::cout << "tag starts    = " << tag.substr(0, 60) << "...\n";
    std::cout << "tag ends      = ..." << tag.substr(tag.size() - 40) << "\n";

    // poora tag (bahut bada hai, isliye file me likh dete hain — page me daalne ke liye)
    const std::string page = "<!doctype html>\n<html><head><meta charset=\"utf-8\">\n" + tag +
                             "\n</head><body>\n"
                             "<div wire:id=\"c1\" wire:name=\"counter\" wire:snapshot=\"...\">\n"
                             "  <button wire:click=\"increment\">+1</button>\n"
                             "</div>\n</body></html>\n";
    const std::string out = "live_script_example.html";
    nova::FileSystem::writeAll(out, page);
    std::cout << "page likhi   = " << out << " (" << page.size() << " bytes)\n";

    // ---- 4. poora script tag stdout par (jaisa maanga gaya) ----
    std::cout << "\n---- scriptTag() ----\n" << tag << "\n";

    return 0;
}
