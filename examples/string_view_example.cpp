// ============================================================
//  examples/string_view_example.cpp — nova::StringView (bina copy)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_string_view_example
//      ./build/example_string_view_example
// ============================================================

#include <nova/String/StringView.hpp>

#include <iostream>
#include <string>
#include <vector>

int main()
{
    // StringView text ko copy nahi karta, sirf point karta hai.
    // Isliye jis std::string par ye bana hai wo zinda rehna chahiye.
    const std::string line = "  hello world  ";
    const nova::StringView v(line);

    std::cout << "size = " << v.size() << "\n";
    std::cout << "startsWith hello (trim ke baad): "
              << (v.trim().startsWith("hello") ? "yes" : "no") << "\n";

    const nova::StringView trimmed = v.trim();          // still a view, no copy
    std::cout << "trimmed = [" << trimmed.toString() << "]\n";

    // split -> vector<StringView> (copy nahi)
    const std::vector<nova::StringView> words = trimmed.split(' ');
    std::cout << "words = " << words.size() << "\n";
    for (const nova::StringView& w : words) {
        std::cout << "  " << w.toString() << "\n";
    }

    // search / compare
    std::cout << "contains world: " << (trimmed.contains("world") ? "yes" : "no") << "\n";
    std::cout << "indexOf world = " << trimmed.indexOf("world") << "\n";
    std::cout << "equals hello: " << (nova::StringView("hello") == std::string_view("hello") ? "yes" : "no") << "\n";

    // substr bhi view hi deta hai
    std::cout << "substr(0, 5) = " << trimmed.substr(0, 5).toString() << "\n";

    return 0;
}
