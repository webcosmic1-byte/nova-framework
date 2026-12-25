// ============================================================
//  nova::StringBuilder self-check
//
//  g++ -std=c++17 -Iinclude tests/String/StringBuilderTest.cpp \
//      src/String/StringBuilder.cpp -o sb_test && ./sb_test
// ============================================================

#include <nova/String/StringBuilder.hpp>

#include <cstdio>
#include <string>

using nova::StringBuilder;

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

void checkInt(const char* name, long long got, long long expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-22s %lld\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-22s got %lld, expected %lld\n", gNum, name, got, expected);
    }
}

void checkBool(const char* name, bool got, bool expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-22s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-22s got %s, expected %s\n",
                    gNum, name, got ? "true" : "false", expected ? "true" : "false");
    }
}

} // namespace

int main()
{
    std::printf("nova::StringBuilder self-check\n");
    std::printf("==============================\n\n");

    checkStr("default/empty", StringBuilder().str(), "");
    checkStr("ctor/string", StringBuilder(std::string("hi")).str(), "hi");
    checkStr("ctor/cstr", StringBuilder("hi").str(), "hi");

    checkStr("append/string", StringBuilder().append("foo").append("bar").str(), "foobar");
    checkStr("append/cstr", StringBuilder().append("abc").str(), "abc");
    checkStr("append/char", StringBuilder("ab").append('c').str(), "abc");
    checkStr("append/int", StringBuilder("n=").append(42).str(), "n=42");
    checkStr("append/long long", StringBuilder("n=").append(123456789012LL).str(), "n=123456789012");
    checkStr("append/double", StringBuilder().append(3.14159, 2).str(), "3.14");
    checkStr("append/double default", StringBuilder().append(1.5).str(), "1.500000");
    checkStr("appendLine", StringBuilder().appendLine("a").appendLine("b").str(), "a\nb\n");
    checkStr("appendLine/empty", StringBuilder().appendLine().str(), "\n");
    checkStr("appendRepeated", StringBuilder().appendRepeated("ab", 3).str(), "ababab");
    checkStr("insert", StringBuilder("ac").insert(1, "b").str(), "abc");
    checkStr("insert/end", StringBuilder("ab").insert(99, "c").str(), "abc");

    {
        StringBuilder sb("hello");
        sb.clear();
        checkStr("clear", sb.str(), "");
    }
    {
        StringBuilder sb;
        sb.reserve(100).append("ok");
        checkInt("reserve/size", static_cast<long long>(sb.size()), 2);
        checkBool("empty/false", sb.empty(), false);
    }
    {
        StringBuilder sb("abc");
        checkStr("toString", sb.toString(), "abc");
        checkStr("str/no copy", sb.str(), "abc");
    }
    {
        StringBuilder sb("abc");
        std::string taken = sb.take();
        checkStr("take/out", taken, "abc");
        checkStr("take/empty after", sb.str(), "");
    }

    checkStr("operator<< / string", (StringBuilder() << std::string("x") << "y" << 'z').str(), "xyz");
    checkStr("operator<< / int", (StringBuilder() << 7 << "-" << 8).str(), "7-8");
    checkStr("operator<< / double", (StringBuilder() << 1.25).str(), "1.250000");
    checkStr("chain", StringBuilder().append("a").append('b').append(1).append("c").str(), "ab1c");

    // ---- regression: size_t no longer ambiguous, big double is not cut at 64 chars ----
    {
        const std::size_t n = 12345;
        checkStr("operator<< / size_t", (StringBuilder() << n).str(), "12345");
        checkStr("append / size_t", StringBuilder().append(n).str(), "12345");
        checkStr("operator<< / unsigned", (StringBuilder() << 7u).str(), "7");
    }
    {
        const std::string big = StringBuilder().append(1e300).str();
        checkBool("append(double) 1e300 not cut", big.size() > 300, true);
        checkBool("append(double) 1e300 starts with 1", !big.empty() && big[0] == '1', true);
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
