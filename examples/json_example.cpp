// ============================================================
//  examples/json_example.cpp — nova::Json (parse, read, change, dump)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_json_example
//      ./build/example_json_example
// ============================================================

#include <nova/Json/Json.hpp>

#include <iostream>
#include <string>

int main()
{
    // ---- parse ----
    const std::string text = R"({"name":"nova","port":8080,"tags":["cpp","web"],"db":{"host":"localhost"}})";
    const nova::Json cfg = nova::Json::parse(text);

    std::cout << "name   = " << cfg["name"].asString() << "\n";
    std::cout << "port   = " << cfg["port"].toInt() << "\n";
    std::cout << "db.host= " << cfg["db"]["host"].asString() << "\n";
    std::cout << "isValid= " << (nova::Json::isValid(text) ? "yes" : "no") << "\n";

    // missing key: const Json par null aata hai (key add nahi hoti), value() default deta hai
    std::cout << "missing isNull = " << (cfg["nope"].isNull() ? "yes" : "no") << "\n";
    std::cout << "value(default) = " << cfg.value("nope", "fallback").asString() << "\n";

    // ---- banana ----
    nova::Json user = nova::Json::object({{"name", "Aarav"}, {"age", 30}});
    nova::Json nums = nova::Json::array({1, 2, 3});
    std::cout << "user   = " << user.dump() << "\n";
    std::cout << "nums   = " << nums.dump() << "\n";

    // ---- badalna ----
    user["age"] = 31;
    user["city"] = "Pune";
    user["skills"].pushBack("C++");
    user["skills"].pushBack("SQL");
    std::cout << "user   = " << user.dump() << "\n";

    std::cout << "contains city: " << (user.contains("city") ? "yes" : "no") << "\n";
    std::cout << "keys:";
    for (const std::string& k : user.keys()) std::cout << " " << k;
    std::cout << "\n";

    // ---- iterate ----
    for (const auto& v : nums) {
        std::cout << "num: " << v.toInt() << "\n";
    }
    for (auto it = user.begin(); it != user.end(); ++it) {
        std::cout << "  " << it.key() << " = " << (*it).dump() << "\n";
    }

    // ---- dump ----
    std::cout << "pretty:\n" << user.dump(2) << "\n";

    // ---- flatten / unflatten ----
    nova::Json flat = nova::Json::object({{"a.b.c", 1}}).flatten();
    std::cout << "unflatten = " << flat.unflatten().dump() << "\n";

    // ---- errors: ek base class pakad lo ----
    try {
        nova::Json::parse("{oops");
    } catch (const nova::JsonError& e) {
        std::cout << "parse error caught: " << e.what() << "\n";
    }

    return 0;
}
