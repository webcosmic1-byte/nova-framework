// ============================================================
//  nova::Slug self-check
//
//  g++ -std=c++17 -Iinclude tests/String/SlugTest.cpp \
//      src/String/Slug.cpp -o slug_test && ./slug_test
// ============================================================

#include <nova/String/Slug.hpp>

#include <cstdio>
#include <string>

using nova::Slug;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-22s \"%s\"\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-22s got \"%s\", expected \"%s\"\n",
                    gNum, name, got.c_str(), expected.c_str());
    }
}

} // namespace

int main()
{
    std::printf("nova::Slug self-check\n");
    std::printf("=====================\n\n");

    checkStr("basic", Slug::make("Hello World"), "hello-world");
    checkStr("punctuation", Slug::make("Hello, World!"), "hello-world");
    checkStr("numbers", Slug::make("Hello, World! 2026"), "hello-world-2026");
    checkStr("multiple spaces", Slug::make("a    b"), "a-b");
    checkStr("leading/trailing", Slug::make("  hello  "), "hello");
    checkStr("symbols", Slug::make("C++ 20 Guide"), "c-20-guide");
    checkStr("underscores", Slug::make("hello_world"), "hello-world");
    checkStr("already a slug", Slug::make("hello-world"), "hello-world");
    checkStr("empty", Slug::make(""), "");
    checkStr("only symbols", Slug::make("!!! ???"), "");
    checkStr("mixed case", Slug::make("MyPageTitle"), "mypagetitle");
    checkStr("custom separator", Slug::make("Hello World", '_'), "hello_world");
    checkStr("custom separator/dot", Slug::make("a b c", '.'), "a.b.c");

    {
        Slug s("Hello World");
        checkStr("ctor", s.get(), "hello-world");
        s.set("New Title");
        checkStr("set", s.get(), "new-title");
        checkStr("toString", s.toString(), "new-title");
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
