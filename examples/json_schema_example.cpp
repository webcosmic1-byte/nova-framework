// ============================================================
//  examples/json_schema_example.cpp — nova::JsonSchema (validate JSON)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_json_schema_example
//      ./build/example_json_schema_example
// ============================================================

#include <nova/Json/JsonSchema.hpp>

#include <iostream>
#include <string>

int main()
{
    const nova::Json schema = nova::Json::parse(R"({
        "type": "object",
        "required": ["name", "email"],
        "properties": {
            "name":  {"type": "string", "minLength": 3},
            "email": {"type": "string", "pattern": "@"},
            "age":   {"type": "integer", "minimum": 1, "maximum": 120}
        }
    })");

    const nova::JsonSchema checker(schema);

    const nova::Json good = nova::Json::parse(R"({"name":"Aarav","email":"a@b.com","age":30})");
    const nova::Json bad  = nova::Json::parse(R"({"name":"A","email":"nope","age":200})");

    std::cout << "good valid? " << (checker.validate(good) ? "yes" : "no") << "\n";
    std::cout << "bad valid?  " << (checker.validate(bad) ? "yes" : "no") << "\n";

    for (const std::string& err : checker.errors(bad)) {
        std::cout << "  error: " << err << "\n";
    }
    std::cout << "first error: " << checker.firstError(bad) << "\n";

    // one-shot helper
    std::cout << "check() = " << (nova::JsonSchema::check(good, schema) ? "yes" : "no") << "\n";

    return 0;
}
