// ============================================================
//  examples/string_builder_example.cpp — nova::StringBuilder
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_string_builder_example
//      ./build/example_string_builder_example
// ============================================================

#include <nova/String/StringBuilder.hpp>

#include <iostream>

int main()
{
    nova::StringBuilder sb;

    // stream style: kai tarah ki value ek hi buffer me
    sb << "user=" << 42 << " name=" << std::string("nova");
    sb.appendLine();                                  // '\n'
    sb.append("score=").append(3.14159, 2);            // double, 2 decimal
    sb.appendLine();
    sb.appendRepeated("-", 20).appendLine();

    std::cout << sb.str();                             // buffer (no copy)
    std::cout << "size = " << sb.size() << "\n";

    // insert / clear
    nova::StringBuilder b2("world");
    b2.insert(0, "hello ");
    std::cout << b2.toString() << "\n";                // "hello world"

    // take(): buffer bahar nikal jata hai, builder khali ho jata hai
    std::string out = b2.take();
    std::cout << "taken: " << out << " | empty after take: " << (b2.empty() ? "yes" : "no") << "\n";

    // reserve: pehle se jagah
    nova::StringBuilder csv;
    csv.reserve(64);
    for (int i = 0; i < 5; ++i) {
        if (i > 0) csv << ", ";
        csv << i * i;
    }
    std::cout << csv.toString() << "\n";               // "0, 1, 4, 9, 16"

    return 0;
}
