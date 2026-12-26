// ============================================================
//  examples/str_example.cpp — nova::Str (fluent string)
//
//  Build:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_str_example
//      ./build/example_str_example
// ============================================================

#include <nova/String/Str.hpp>

#include <iostream>

int main()
{
    // badalne wale methods chain me chalte hain, get() se std::string milta hai
    std::cout << nova::Str("  Hello, World!  ").trim().toLower().get() << "\n";
    std::cout << nova::Str("hello_world").toPascalCase().get() << "\n";
    std::cout << nova::Str("Hello World").toSnakeCase().get() << "\n";
    std::cout << nova::Str("hello").reverse().get() << "\n";
    std::cout << nova::Str("hello").padLeft(8, '.').get() << "\n";
    std::cout << nova::Str("a-b-c").replaceAll("-", "_").get() << "\n";

    // slice / take
    std::cout << nova::Str("nova-framework").takeFirst(4).get() << "\n";       // "nova"
    std::cout << nova::Str("file.tar.gz").substringAfterLast(".").get() << "\n"; // "gz"
    std::cout << nova::Str("(inside)").between("(", ")").get() << "\n";

    // encode / decode
    std::cout << nova::Str("a b").urlEncode().get() << "\n";                  // "a+b"
    std::cout << nova::Str("AB").toHex().get() << "\n";                       // "4142"
    std::cout << nova::Str("hello").base64Encode().get() << "\n";             // "aGVsbG8="
    std::cout << nova::Str("<b>hi</b>").htmlEscape().get() << "\n";

    // read-only queries: ye string nahi badalte
    const nova::Str s("  Nova Framework  ");
    std::cout << "length=" << s.length() << "\n";
    std::cout << "contains Nova: " << (s.contains("Nova") ? "yes" : "no") << "\n";
    std::cout << "startsWith Nova: " << (s.startsWith("  Nova") ? "yes" : "no") << "\n";
    std::cout << "indexOf Fram = " << s.indexOf("Fram") << "\n";

    // checks
    std::cout << "123 numeric: " << (nova::Str("123").isNumeric() ? "yes" : "no") << "\n";
    std::cout << "madam palindrome: " << (nova::Str("madam").isPalindrome() ? "yes" : "no") << "\n";
    std::cout << "  blank: " << (nova::Str("   ").isBlank() ? "yes" : "no") << "\n";

    // split / convert
    const std::vector<std::string> parts = nova::Str("a,b,c").split(",");
    std::cout << "split size = " << parts.size() << "\n";
    std::cout << "toInt(42) = " << nova::Str("42").toInt() << "\n";
    std::cout << "toDouble(3.5) = " << nova::Str("3.5").toDouble() << "\n";
    std::cout << "toBool(yes) = " << (nova::Str("yes").toBool() ? "true" : "false") << "\n";

    return 0;
}
