// ============================================================
//  nova::Wildcard self-check
//
//  g++ -std=c++17 -Iinclude tests/String/WildcardTest.cpp \
//      src/String/Wildcard.cpp -o wc_test && ./wc_test
// ============================================================

#include <nova/String/Wildcard.hpp>

#include <cstdio>
#include <string>

using nova::Wildcard;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

void checkBool(const char* name, bool got, bool expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-26s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-26s got %s, expected %s\n",
                    gNum, name, got ? "true" : "false", expected ? "true" : "false");
    }
}

} // namespace

int main()
{
    std::printf("nova::Wildcard self-check\n");
    std::printf("=========================\n\n");

    checkBool("exact", Wildcard::match("hello", "hello"), true);
    checkBool("exact/miss", Wildcard::match("hello", "hell"), false);

    checkBool("star/end", Wildcard::match("*.hpp", "Str.hpp"), true);
    checkBool("star/end miss", Wildcard::match("*.hpp", "Str.cpp"), false);
    checkBool("star/middle", Wildcard::match("a*c", "abbbc"), true);
    checkBool("star/middle empty", Wildcard::match("a*c", "ac"), true);
    checkBool("star/start", Wildcard::match("*.txt", "notes.txt"), true);
    checkBool("star/everything", Wildcard::match("*", "anything at all"), true);
    checkBool("star/everything empty", Wildcard::match("*", ""), true);
    checkBool("star/multiple", Wildcard::match("*a*b*", "xxaxxbxx"), true);
    checkBool("star/multiple miss", Wildcard::match("*a*b*", "xxaxx"), false);

    checkBool("question", Wildcard::match("h?llo", "hello"), true);
    checkBool("question/miss", Wildcard::match("h?llo", "hllo"), false);
    checkBool("question/mix", Wildcard::match("route/?", "route/1"), true);
    checkBool("question/mix miss", Wildcard::match("route/?", "route/12"), false);

    checkBool("empty pattern/text", Wildcard::match("", ""), true);
    checkBool("empty pattern", Wildcard::match("", "x"), false);
    checkBool("only stars", Wildcard::match("**", "abc"), true);

    checkBool("ignore case", Wildcard::matchIgnoreCase("*.HPP", "str.hpp"), true);
    checkBool("ignore case/miss", Wildcard::match("*.HPP", "str.hpp"), false);

    {
        Wildcard w("*.cpp");
        checkBool("instance/match", w.matches("Str.cpp"), true);
        checkBool("instance/miss", w.matches("Str.hpp"), false);
        checkBool("instance/ignore case", w.matchesIgnoreCase("STR.CPP"), true);
        w.set("*.hpp");
        checkBool("instance/set", w.matches("Str.hpp"), true);
        checkBool("instance/get", w.get() == "*.hpp", true);
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
