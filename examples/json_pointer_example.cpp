// ============================================================
//  examples/json_pointer_example.cpp — nova::JsonPointer (RFC 6901)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_json_pointer_example
//      ./build/example_json_pointer_example
// ============================================================

#include <nova/Json/Json.hpp>
#include <nova/Json/JsonPointer.hpp>

#include <iostream>

int main()
{
    nova::Json doc = nova::Json::parse(R"({
        "users": [
            {"name": "Aarav", "age": 30},
            {"name": "Maya",  "age": 25}
        ]
    })");

    // "/users/0/name" -> users -> 0 -> name
    const nova::JsonPointer p("/users/0/name");
    std::cout << "pointer   = " << p.toString() << "\n";
    std::cout << "value     = " << doc.atPointer(p).asString() << "\n";
    std::cout << "exists    = " << (doc.containsPointer(p) ? "yes" : "no") << "\n";

    // pointer ke tokens
    std::cout << "tokens:";
    for (const std::string& t : p.tokens()) std::cout << " [" << t << "]";
    std::cout << "\n";

    // back / pushBack
    std::cout << "back      = " << p.back().toString() << "\n";          // "/users/0"
    std::cout << "pushBack  = " << p.pushBack("age").toString() << "\n"; // "/users/0/name/age"

    // pointer se likhna
    nova::JsonPointer agePtr("/users/1/age");
    doc.atPointer(agePtr) = 26;
    std::cout << "updated   = " << doc.atPointer(agePtr).toInt() << "\n";

    // string pointer bhi chal jata hai
    std::cout << "direct    = " << doc.atPointer("/users/1/name").asString() << "\n";

    // root pointer = poora document
    const nova::JsonPointer root;
    std::cout << "isRoot    = " << (root.isRoot() ? "yes" : "no") << "\n";

    // galat pointer text -> JsonPointerError
    try {
        nova::JsonPointer bad("users/0");    // '/' se shuru nahi hota
    } catch (const nova::JsonError& e) {
        std::cout << "bad pointer: " << e.what() << "\n";
    }

    return 0;
}
