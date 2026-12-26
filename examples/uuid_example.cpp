// ============================================================
//  examples/uuid_example.cpp — nova::Uuid (v3 / v4 / v5)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_uuid_example
//      ./build/example_uuid_example
// ============================================================

#include <nova/Uuid.hpp>

#include <iostream>

int main()
{
    // ---- v4: random ----
    const nova::Uuid a = nova::Uuid::v4();
    std::cout << "v4        = " << a.toString() << "\n";
    std::cout << "version   = " << a.version() << "\n";
    std::cout << "variant   = " << a.variant() << "\n";

    // ---- v5: name based (SHA-1) ----
    const nova::Uuid b = nova::Uuid::v5(nova::Uuid::dns(), "www.example.com");
    std::cout << "v5 dns    = " << b.toString() << "\n";     // 2ed6657d-e927-568b-95e1-2665a8aea6a2
    std::cout << "isV5      = " << (b.isV5() ? "yes" : "no") << "\n";

    // ---- v3: name based (MD5) ----
    const nova::Uuid c = nova::Uuid::v3(nova::Uuid::url(), "https://example.com");
    std::cout << "v3 url    = " << c.toString() << "\n";

    // ---- parse: kai text forms chalti hain ----
    const nova::Uuid d("6ba7b810-9dad-11d1-80b4-00c04fd430c8");
    std::cout << "parsed    = " << d.toString() << "\n";
    std::cout << "isValid   = " << (nova::Uuid::isValid("not-a-uuid") ? "yes" : "no") << "\n";

    nova::Uuid out;
    if (nova::Uuid::tryParse("6ba7b8109dad11d180b400c04fd430c8", out)) {
        std::cout << "compact   = " << out.toString() << "\n";
    }

    // ---- text forms ----
    std::cout << "upper     = " << a.toUpperString() << "\n";
    std::cout << "compact   = " << a.toCompactString() << "\n";
    std::cout << "braced    = " << a.toBracedString() << "\n";
    std::cout << "urn       = " << a.toUrn() << "\n";

    // ---- nil / max ----
    std::cout << "nil       = " << nova::Uuid::nil().toString() << " isNil="
              << (nova::Uuid::nil().isNil() ? "yes" : "no") << "\n";

    // ---- compare + hash (unordered_set me key) ----
    std::cout << "equal     = " << (a == a ? "yes" : "no") << "\n";
    std::cout << "hash      = " << a.hash() << "\n";

    // ---- galat text -> UuidError ----
    try {
        nova::Uuid bad("xyz");
    } catch (const nova::UuidError& e) {
        std::cout << "bad uuid: " << e.what() << "\n";
    }

    return 0;
}
