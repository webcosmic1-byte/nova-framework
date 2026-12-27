// ============================================================
//  nova::Result / nova::Error — chhota example
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_result_example
// ============================================================

#include <nova/Result.hpp>

#include <iostream>
#include <string>

static nova::Result<int> divide(int a, int b)
{
    if (b == 0) return nova::Result<int>::fail(nova::Error("zero se divide nahi hota"));
    return nova::Result<int>::ok(a / b);
}

int main()
{
    const nova::Result<int> good = divide(10, 2);
    if (good) {
        std::cout << "10 / 2 = " << good.value() << "\n";
    }

    const nova::Result<int> bad = divide(10, 0);
    if (bad.isError()) {
        std::cout << "10 / 0 -> error: " << bad.error().message() << "\n";
        std::cout << "fallback value: " << bad.valueOr(-1) << "\n";
    }

    const nova::Error withCode(404, "page nahi mila");
    std::cout << "Error toString: " << withCode.toString() << "\n";

    const nova::Result<void> ok = nova::Result<void>::ok();
    std::cout << "Result<void> isOk: " << (ok.isOk() ? "true" : "false") << "\n";

    const nova::Result<std::string> name = nova::Result<std::string>::ok("Nova");
    std::cout << "name: " << name.value() << " (len " << name->size() << ")\n";

    return 0;
}
