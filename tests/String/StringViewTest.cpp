// ============================================================
//  nova::StringView self-check
//
//  g++ -std=c++17 -Iinclude tests/String/StringViewTest.cpp \
//      src/String/StringView.cpp -o sv_test && ./sv_test
// ============================================================

#include <nova/String/StringView.hpp>

#include <cstdio>
#include <string>

using nova::StringView;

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
    std::printf("nova::StringView self-check\n");
    std::printf("===========================\n\n");

    std::string text = "  hello world  ";

    checkInt("default/size", static_cast<long long>(StringView().size()), 0);
    checkInt("from string", static_cast<long long>(StringView(text).size()), static_cast<long long>(text.size()));
    checkInt("from cstr", static_cast<long long>(StringView("abc").size()), 3);
    checkStr("toString", StringView("abc").toString(), "abc");

    checkBool("empty", StringView().empty(), true);
    checkInt("length", static_cast<long long>(StringView("abcd").length()), 4);
    checkBool("data", StringView("abc").data() != nullptr, true);

    checkInt("at", StringView("hello").at(1), 'e');
    checkInt("front", StringView("hello").front(), 'h');
    checkInt("back", StringView("hello").back(), 'o');
    checkInt("front/empty", StringView().front(), '\0');

    checkStr("substr", StringView("abcdef").substr(2, 3).toString(), "cde");
    checkStr("substr/to end", StringView("abcdef").substr(3).toString(), "def");
    checkStr("substr/out of range", StringView("abc").substr(99).toString(), "");
    checkStr("trim", StringView(text).trim().toString(), "hello world");
    checkStr("trim/then substr", StringView(text).trim().substr(0, 5).toString(), "hello");

    checkBool("startsWith", StringView("hello").startsWith("he"), true);
    checkBool("endsWith", StringView("hello").endsWith("lo"), true);
    checkBool("contains", StringView("hello world").contains("lo w"), true);
    checkInt("indexOf", StringView("hello").indexOf("l"), 2);
    checkInt("indexOf/missing", StringView("hello").indexOf("z"), -1);

    checkBool("compare/lt", StringView("abc").compare("abd") < 0, true);
    checkBool("equals", StringView("abc").equals("abc"), true);
    checkBool("equalsIgnoreCase", StringView("AbC").equalsIgnoreCase("aBc"), true);
    checkBool("operator==", StringView("abc") == "abc", true);
    checkBool("operator!=", StringView("abc") != "abd", true);
    checkBool("operator<", StringView("abc") < "abd", true);

    {
        const auto parts = StringView("a,b,c").split(',');
        checkInt("split/count", static_cast<long long>(parts.size()), 3);
        checkStr("split/first", parts.empty() ? std::string() : parts[0].toString(), "a");
        checkStr("split/last", parts.empty() ? std::string() : parts.back().toString(), "c");
        checkInt("split/empty", static_cast<long long>(StringView().split(',').size()), 0);
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
