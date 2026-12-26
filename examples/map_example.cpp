// ============================================================
//  examples/map_example.cpp — nova::Map (key -> Json value)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_map_example
//      ./build/example_map_example
// ============================================================

#include <nova/Map.hpp>

#include <iostream>

int main()
{
    // ---- banana ----
    nova::Map m = {{"name", "Nova"}, {"port", 8080}, {"debug", true}};
    std::cout << "size      = " << m.size() << "\n";
    std::cout << "name      = " << m.getString("name") << "\n";
    std::cout << "port      = " << m.getInt("port") << "\n";
    std::cout << "debug     = " << (m.getBool("debug") ? "true" : "false") << "\n";
    std::cout << "missing   = " << m.getInt("missing", 99) << "\n";
    std::cout << "has name  = " << (m.has("name") ? "yes" : "no") << "\n";

    // ---- change (chainable) ----
    m.set("host", "127.0.0.1").remove("debug");
    std::cout << "json      = " << m.toJson().dump() << "\n";

    // ---- views ----
    std::cout << "keys:";
    for (const std::string& k : m.keys()) std::cout << " " << k;
    std::cout << "\n";

    // ---- transform ----
    const nova::Map only = m.only({"name", "port"});
    std::cout << "only      = " << only.toJson().dump() << "\n";

    const nova::Map upper = m.map([](const std::string& key, const nova::Json& v) {
        if (v.isString()) return nova::Json(key + "=" + v.asString());
        return v;
    });
    std::cout << "map       = " << upper.toJson().dump() << "\n";

    const nova::Map filtered = m.filter([](const std::string&, const nova::Json& v) {
        return v.isString();
    });
    std::cout << "filter    = " << filtered.toJson().dump() << "\n";

    // ---- Json se / Json me ----
    const nova::Json j = nova::Json::object({{"a", 1}, {"b", 2}});
    const nova::Map fromJson = nova::Map::fromJson(j);
    std::cout << "fromJson  = " << fromJson.toJson().dump() << "\n";

    // ---- merge / setDefault ----
    nova::Map cfg = {{"port", 8080}};
    cfg.setDefault("port", 9000);        // pehle se hai -> nahi badlega
    cfg.setDefault("host", "localhost"); // naya key -> add
    std::cout << "cfg       = " << cfg.toJson().dump() << "\n";

    return 0;
}
