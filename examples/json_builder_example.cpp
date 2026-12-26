// ============================================================
//  examples/json_builder_example.cpp — nova::JsonBuilder (step by step JSON)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_json_builder_example
//      ./build/example_json_builder_example
// ============================================================

#include <nova/Json/JsonBuilder.hpp>

#include <iostream>

int main()
{
    // object step by step
    const nova::Json user = nova::JsonBuilder::object()
                                .set("name", "nova")
                                .set("version", 2)
                                .set("active", true)
                                .build();
    std::cout << "user = " << user.dump() << "\n";

    // array step by step
    const nova::Json nums = nova::JsonBuilder::array()
                                .add(1)
                                .add(2)
                                .add(3)
                                .build();
    std::cout << "nums = " << nums.dump() << "\n";

    // remove / merge
    const nova::Json cleaned = nova::JsonBuilder::object()
                                   .set("name", "nova")
                                   .set("debug", true)
                                   .remove("debug")
                                   .merge(nova::Json::object({{"port", 8080}}))
                                   .build();
    std::cout << "clean = " << cleaned.dump() << "\n";

    // get() se value badal bhi sakte ho (build se pehle)
    nova::JsonBuilder b = nova::JsonBuilder::object();
    b.set("items", nova::JsonBuilder::array().add("a").add("b").build());
    b.get()["count"] = 2;
    std::cout << "final = " << b.build().dump() << "\n";

    return 0;
}
