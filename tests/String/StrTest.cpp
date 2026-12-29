// ============================================================
//  nova::Str self-check
//
//  Build & run (from the repo root):
//      g++ -std=c++17 -Iinclude tests/String/StrTest.cpp src/String/Str.cpp -o str_test
//      ./str_test
//
//  Or with CMake:  cmake --build build && ctest --test-dir build
//  Exit code 0 = all checks passed, 1 = something failed.
// ============================================================

#include <nova/String/Str.hpp>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

using nova::Str;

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

void checkChar(const char* name, char got, char expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-22s '%c'\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-22s got '%c', expected '%c'\n", gNum, name, got, expected);
    }
}

void checkVec(const char* name, const std::vector<std::string>& got,
              const std::vector<std::string>& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-22s %zu items\n", gNum, name, got.size());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-22s vector mismatch (got %zu items, expected %zu)\n",
                    gNum, name, got.size(), expected.size());
    }
}

} // namespace

int main()
{
    std::printf("nova::Str self-check\n");
    std::printf("====================\n\n");

    // ---------- constructor / accessors ----------
    checkStr("ctor/default", Str().get(), "");
    checkStr("ctor/string", Str(std::string("abc")).get(), "abc");
    checkStr("ctor/cstr", Str("xyz").get(), "xyz");
    checkStr("set", Str("a").set("b").get(), "b");
    checkStr("reset", Str("abc").reset().get(), "");

    // ---------- chaining ----------
    checkStr("chain/sheet",
             Str("  Hello World  ").trim().toLower().replaceAll(" ", "-").get(),
             "hello-world");

    std::printf("\n--- 1. Append / Prepend ---\n");
    checkStr("append", Str("foo").append("bar").get(), "foobar");
    checkStr("prepend", Str("bar").prepend("foo").get(), "foobar");
    checkStr("appendChar", Str("ab").appendChar('c').get(), "abc");
    checkStr("prependChar", Str("bc").prependChar('a').get(), "abc");
    checkStr("appendLine", Str("hi").appendLine(" there").get(), "hi there\n");
    checkStr("appendRepeated", Str("ab").appendRepeated("cd", 2).get(), "abcdcd");
    checkStr("repeat", Str("ab").repeat(3).get(), "ababab");
    checkStr("insertAt", Str("ac").insertAt(1, "b").get(), "abc");
    checkStr("insertCharAt", Str("ac").insertCharAt(1, 'b').get(), "abc");

    std::printf("\n--- 2. Erase / Remove ---\n");
    checkStr("eraseAt", Str("abcdef").eraseAt(2, 2).get(), "abef");
    checkStr("eraseChar", Str("banana").eraseChar('a').get(), "bnn");
    checkStr("eraseChars", Str("hello").eraseChars("lo").get(), "he");
    checkStr("remove", Str("banana").remove("na").get(), "ba");
    checkStr("clear", Str("abc").clear().get(), "");
    checkStr("truncate", Str("abcdef").truncate(3).get(), "abc");
    checkStr("truncateWithEllipsis", Str("hello world").truncateWithEllipsis(8).get(), "hello...");
    checkStr("truncateWithEllipsis/short", Str("hi").truncateWithEllipsis(8).get(), "hi");
    checkStr("keepOnly", Str("hello123").keepOnly("aeiou").get(), "eo");
    checkStr("removeSpaces", Str("a b\tc").removeSpaces().get(), "abc");
    checkStr("collapseSpaces", Str("a   b \t c").collapseSpaces().get(), "a b c");
    checkStr("normalizeSpaces", Str("  a   b  ").normalizeSpaces().get(), "a b");

    std::printf("\n--- 3. Trim ---\n");
    checkStr("trim", Str("  hi  ").trim().get(), "hi");
    checkStr("trimLeft", Str("  hi  ").trimLeft().get(), "hi  ");
    checkStr("trimRight", Str("  hi  ").trimRight().get(), "  hi");
    checkStr("trimChars", Str("xxhixx").trimChars("x").get(), "hi");
    checkStr("trimLeftChars", Str("xxhi").trimLeftChars("x").get(), "hi");
    checkStr("trimRightChars", Str("hixx").trimRightChars("x").get(), "hi");

    std::printf("\n--- 4. Case ---\n");
    checkStr("toUpper", Str("Hello").toUpper().get(), "HELLO");
    checkStr("toLower", Str("Hello").toLower().get(), "hello");
    checkStr("capitalize", Str("hELLO").capitalize().get(), "Hello");
    checkStr("toTitleCase", Str("hello WORLD").toTitleCase().get(), "Hello World");
    checkStr("swapCase", Str("Hello").swapCase().get(), "hELLO");
    checkStr("toCamelCase", Str("hello_world foo").toCamelCase().get(), "helloWorldFoo");
    checkStr("toSnakeCase", Str("helloWorld Foo").toSnakeCase().get(), "hello_world_foo");
    checkStr("toKebabCase", Str("hello_world Foo").toKebabCase().get(), "hello-world-foo");
    checkStr("toPascalCase", Str("hello world").toPascalCase().get(), "HelloWorld");

    std::printf("\n--- 5. Replace ---\n");
    checkStr("replaceAll", Str("a-b-c").replaceAll("-", "+").get(), "a+b+c");
    checkStr("replaceFirst", Str("a-b-c").replaceFirst("-", "+").get(), "a+b-c");
    checkStr("replaceLast", Str("a-b-c").replaceLast("-", "+").get(), "a-b+c");
    checkStr("replaceChar", Str("hello").replaceChar('l', 'x').get(), "hexxo");
    checkStr("replaceAt", Str("hello").replaceAt(1, 3, "i").get(), "hio");
    checkStr("regexReplace", Str("a1b2c3").regexReplace("[0-9]", "#").get(), "a#b#c#");
    checkStr("removeRegex", Str("a1b2c3").removeRegex("[0-9]").get(), "abc");

    std::printf("\n--- 6. Pad / Wrap ---\n");
    checkStr("padLeft", Str("42").padLeft(5, '0').get(), "00042");
    checkStr("padRight", Str("42").padRight(5, '.').get(), "42...");
    checkStr("padCenter", Str("ab").padCenter(6, '*').get(), "**ab**");
    checkStr("zeroPad", Str("7").zeroPad(3).get(), "007");
    checkStr("wrap", Str("hi").wrap("[", "]").get(), "[hi]");
    checkStr("quote", Str("hi").quote().get(), "\"hi\"");
    checkStr("unquote", Str("\"hi\"").unquote().get(), "hi");

    std::printf("\n--- 7. Reverse / Reorder ---\n");
    checkStr("reverse", Str("abc").reverse().get(), "cba");
    checkStr("reverseWords", Str("one two three").reverseWords().get(), "three two one");
    checkStr("sortChars", Str("dcba").sortChars().get(), "abcd");
    checkStr("shuffleChars/len", Str("abcdef").shuffleChars().get().size() == 6 ? "6" : "?", "6");
    checkStr("rotateLeft", Str("abcdef").rotateLeft(2).get(), "cdefab");
    checkStr("rotateRight", Str("abcdef").rotateRight(2).get(), "efabcd");
    checkStr("dedupe", Str("aabbcc").dedupe().get(), "abc");
    checkStr("dedupeWords", Str("a a b b a").dedupeWords().get(), "a b a");

    std::printf("\n--- 8. Slice / Take ---\n");
    checkStr("substring", Str("abcdef").substring(2, 3).get(), "cde");
    checkStr("takeFirst", Str("abcdef").takeFirst(3).get(), "abc");
    checkStr("takeLast", Str("abcdef").takeLast(2).get(), "ef");
    checkStr("dropFirst", Str("abcdef").dropFirst(4).get(), "ef");
    checkStr("dropLast", Str("abcdef").dropLast(4).get(), "ab");
    checkStr("between", Str("(hello)").between("(", ")").get(), "hello");
    checkStr("substringBefore", Str("key=value").substringBefore("=").get(), "key");
    checkStr("substringAfter", Str("key=value").substringAfter("=").get(), "value");
    checkStr("substringBeforeLast", Str("a.b.c").substringBeforeLast(".").get(), "a.b");
    checkStr("substringAfterLast", Str("a.b.c").substringAfterLast(".").get(), "c");

    std::printf("\n--- 9. Encode / Decode ---\n");
    checkStr("toHex", Str("AB").toHex().get(), "4142");
    checkStr("fromHex", Str("4142").fromHex().get(), "AB");
    checkStr("rot13", Str("Hello").rot13().get(), "Uryyb");
    checkStr("caesar", Str("abc").caesar(1).get(), "bcd");
    checkStr("urlEncode", Str("a b&c").urlEncode().get(), "a%20b%26c");
    checkStr("urlDecode", Str("a%20b%26c").urlDecode().get(), "a b&c");
    checkStr("htmlEscape", Str("<a href=\"x\">").htmlEscape().get(), "&lt;a href=&quot;x&quot;&gt;");
    checkStr("htmlUnescape", Str("&lt;a href=&quot;x&quot;&gt;").htmlUnescape().get(), "<a href=\"x\">");
    checkStr("base64Encode", Str("Hello").base64Encode().get(), "SGVsbG8=");
    checkStr("base64Decode", Str("SGVsbG8=").base64Decode().get(), "Hello");

    std::printf("\n--- 10. Path helpers ---\n");
    checkStr("appendPath", Str("src").appendPath("main.cpp").get(), "src/main.cpp");
    checkStr("appendPath/slash", Str("src/").appendPath("/main.cpp").get(), "src/main.cpp");
    checkStr("normalizeSlashes", Str("a\\b\\c").normalizeSlashes().get(), "a/b/c");
    checkStr("fileName", Str("a/b/main.cpp").fileName().get(), "main.cpp");
    checkStr("fileExtension", Str("main.cpp").fileExtension().get(), "cpp");
    checkStr("stripExtension", Str("main.cpp").stripExtension().get(), "main");

    std::printf("\n--- Queries: size & character access ---\n");
    checkInt("length", static_cast<long long>(Str("hello").length()), 5);
    checkInt("size", static_cast<long long>(Str("hello").size()), 5);
    checkBool("empty", Str("").empty(), true);
    checkBool("empty/false", Str("a").empty(), false);
    checkChar("at", Str("hello").at(1), 'e');
    checkChar("front", Str("hello").front(), 'h');
    checkChar("back", Str("hello").back(), 'o');

    std::printf("\n--- Queries: search ---\n");
    checkBool("contains", Str("hello world").contains("lo w"), true);
    checkBool("containsChar", Str("hello").containsChar('e'), true);
    checkBool("startsWith", Str("hello").startsWith("he"), true);
    checkBool("endsWith", Str("hello").endsWith("lo"), true);
    checkInt("indexOf", Str("hello").indexOf("l"), 2);
    checkInt("indexOf/not found", Str("hello").indexOf("z"), -1);
    checkInt("lastIndexOf", Str("hello").lastIndexOf("l"), 3);
    checkInt("count", Str("banana").count("an"), 2);
    checkInt("countChar", Str("banana").countChar('a'), 3);

    std::printf("\n--- Queries: compare ---\n");
    checkBool("compare/lt", Str("abc").compare("abd") < 0, true);
    checkBool("equals", Str("abc").equals("abc"), true);
    checkBool("equalsIgnoreCase", Str("AbC").equalsIgnoreCase("aBc"), true);

    std::printf("\n--- Queries: checks ---\n");
    checkBool("isAlpha", Str("abc").isAlpha(), true);
    checkBool("isDigit", Str("123").isDigit(), true);
    checkBool("isAlnum", Str("a1").isAlnum(), true);
    checkBool("isNumeric", Str("3.14").isNumeric(), true);
    checkBool("isInteger", Str("-42").isInteger(), true);
    checkBool("isFloat", Str("3.14e2").isFloat(), true);
    checkBool("isBlank", Str("  \t").isBlank(), true);
    checkBool("isLower", Str("abc").isLower(), true);
    checkBool("isUpper", Str("ABC").isUpper(), true);
    checkBool("isPalindrome", Str("racecar").isPalindrome(), true);
    checkBool("isHexString", Str("1aF").isHexString(), true);
    checkBool("isBinaryString", Str("1011").isBinaryString(), true);
    checkBool("matchesRegex", Str("abc123").matchesRegex("[a-z]+[0-9]+"), true);

    std::printf("\n--- Queries: splitting ---\n");
    checkVec("split", Str("a,b,c").split(","), {"a", "b", "c"});
    checkVec("splitWhitespace", Str("a  b\tc").splitWhitespace(), {"a", "b", "c"});
    checkVec("splitLines", Str("a\nb\nc").splitLines(), {"a", "b", "c"});
    checkVec("words", Str("one two").words(), {"one", "two"});
    checkInt("chars/size", static_cast<long long>(Str("abc").chars().size()), 3);

    std::printf("\n--- Queries: conversions ---\n");
    checkInt("toInt", Str("42").toInt(), 42);
    checkInt("toInt/invalid", Str("abc").toInt(), 0);
    checkInt("toInt/trailing junk", Str("12abc").toInt(), 0);
    checkInt("toInt/leading space", Str(" 42").toInt(), 42);
    checkBool("toDouble/trailing junk", Str("3.14xyz").toDouble() == 0.0, true);
    checkInt("toLong", Str("123456789").toLong(), 123456789);
    checkBool("toDouble", Str("3.5").toDouble() > 3.49 && Str("3.5").toDouble() < 3.51, true);
    checkBool("toBool", Str("yes").toBool(), true);
    checkBool("toBool/false", Str("no").toBool(), false);

    std::printf("\n--- Misc ---\n");
    {
        Str a("x");
        Str b = a.clone();
        checkStr("clone", b.get(), "x");
    }
    {
        Str a("one");
        Str b("two");
        a.swap(b);
        checkStr("swap", a.get() + "|" + b.get(), "two|one");
    }

    // ---- regression: dot-files, repeat(-1), empty split ----
    checkStr("stripExtension/dotfile", Str(".gitignore").stripExtension().get(), ".gitignore");
    checkStr("fileExtension/dotfile", Str(".gitignore").fileExtension().get(), "");
    checkStr("stripExtension/normal", Str("main.cpp").stripExtension().get(), "main");
    checkStr("fileExtension/normal", Str("main.cpp").fileExtension().get(), "cpp");
    checkStr("repeat/negative", Str("abc").repeat(-1).get(), "abc");
    checkStr("repeat/zero", Str("abc").repeat(0).get(), "");
    checkBool("split/empty string", Str("").split(",").empty(), true);
    checkBool("splitLines/empty string", Str("").splitLines().empty(), true);

    // ---- regression: shuffleChars thread-safe (per-thread engine) ----
    {
        const std::string sorted = "abcdefghijklmnopqrstuvwxyz";
        std::atomic<int> bad(0);
        std::vector<std::thread> workers;
        for (int t = 0; t < 8; ++t) {
            workers.emplace_back([&bad, &sorted]() {
                for (int i = 0; i < 200; ++i) {
                    Str s(sorted);
                    s.shuffleChars();
                    std::string got = s.get();
                    std::sort(got.begin(), got.end());
                    if (got != sorted) ++bad;
                }
            });
        }
        for (auto& worker : workers) worker.join();
        checkInt("shuffleChars/concurrent", bad.load(), 0);
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
