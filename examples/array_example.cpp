// ============================================================
//  examples/array_example.cpp — nova::Array (Laravel Collection jaisa)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_array_example
//      ./build/example_array_example
// ============================================================

#include <nova/Array.hpp>

#include <iostream>

int main()
{
    // ---- banana ----
    nova::Array nums = {3, 1, 2};
    std::cout << "join    = " << nums.join(", ") << "\n";
    std::cout << "size    = " << nums.size() << "\n";

    // ---- transform (naya Array deta hai) ----
    const nova::Array doubled = nums.map([](const nova::Json& v) { return v.toInt() * 2; });
    std::cout << "doubled = " << doubled.join(", ") << "\n";

    const nova::Array big = nums.filter([](const nova::Json& v) { return v.toInt() > 1; });
    std::cout << "filter  = " << big.join(", ") << "\n";

    std::cout << "sum     = " << nums.sum() << "\n";
    std::cout << "avg     = " << nums.avg() << "\n";
    std::cout << "max     = " << nums.max().toInt() << "\n";

    // ---- sort (naya Array) ----
    std::cout << "sortAsc = " << nums.sortAsc().join(", ") << "\n";
    std::cout << "sortDesc= " << nums.sortDesc().join(", ") << "\n";

    // ---- range / repeat ----
    std::cout << "range   = " << nova::Array::range(1, 5).join(", ") << "\n";
    std::cout << "repeat  = " << nova::Array::repeat("x", 3).join("") << "\n";

    // ---- objects ki list ----
    nova::Array users = nova::Array::make({
        nova::Json::object({{"name", "Aarav"}, {"city", "Delhi"}}),
        nova::Json::object({{"name", "Maya"},  {"city", "Mumbai"}}),
        nova::Json::object({{"name", "Kiran"}, {"city", "Delhi"}})
    });

    std::cout << "pluck   = " << users.pluck("name").join(", ") << "\n";
    std::cout << "where   = " << users.where("city", "Delhi").pluck("name").join(", ") << "\n";
    std::cout << "groupBy = " << users.groupBy("city").dump() << "\n";
    std::cout << "sortBy  = " << users.sortBy("name").pluck("name").join(", ") << "\n";

    // ---- chunk / flatten / zip ----
    std::cout << "chunk   = " << nova::Array({1, 2, 3, 4, 5}).chunk(2).toJson().dump() << "\n";
    std::cout << "zip     = " << nova::Array({1, 2}).zip(nova::Array({"a", "b"})).toJson().dump() << "\n";

    // ---- push / pop / contains ----
    nova::Array list;
    list.push("a").push("b").push("c");
    std::cout << "list    = " << list.join(", ") << " | contains b: " << (list.contains("b") ? "yes" : "no") << "\n";
    std::cout << "pop     = " << list.pop().asString() << " | now " << list.join(", ") << "\n";

    return 0;
}
