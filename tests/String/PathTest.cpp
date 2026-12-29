// ============================================================
//  nova::Path self-check
//
//  g++ -std=c++17 -Iinclude tests/String/PathTest.cpp \
//      src/String/Path.cpp -o path_test && ./path_test
// ============================================================

#include <nova/String/Path.hpp>

#include <cstdio>
#include <string>
#include <vector>

using nova::Path;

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

} // namespace

int main()
{
    std::printf("nova::Path self-check\n");
    std::printf("=====================\n\n");

    checkStr("default/empty", Path().get(), "");
    checkStr("ctor/string", Path(std::string("a/b")).get(), "a/b");
    checkStr("ctor/cstr", Path("a/b").get(), "a/b");
    checkStr("set", Path("a").set("b").get(), "b");
    checkStr("reset", Path("a").reset().get(), "");

    checkStr("append", Path("src").append("main.cpp").get(), "src/main.cpp");
    checkStr("append/slash", Path("src/").append("/main.cpp").get(), "src/main.cpp");
    checkStr("append/empty", Path("a").append("").get(), "a");
    checkStr("append/into empty", Path().append("a").get(), "a");

    checkStr("normalize/dotdot", Path("src/../src/String").normalize().get(), "src/String");
    checkStr("normalize/double slash", Path("a//b///c").normalize().get(), "a/b/c");
    checkStr("normalize/dot", Path("a/./b").normalize().get(), "a/b");
    checkStr("normalize/absolute", Path("/a/../b").normalize().get(), "/b");
    checkStr("normalize/slashes", Path("a\\b\\c").normalize().get(), "a/b/c");
    checkStr("normalize/drive root", Path("C:/").normalize().get(), "C:/");
    checkBool("normalize/drive root stays absolute", Path("C:/").normalize().isAbsolute(), true);
    checkStr("normalize/drive path", Path("C:/a/../b").normalize().get(), "C:/b");
    checkStr("normalize/drive relative", Path("C:main.cpp").normalize().get(), "C:main.cpp");

    checkStr("normalizeSlashes", Path("a\\b\\c").normalizeSlashes().get(), "a/b/c");

    checkStr("parent", Path("a/b/c.txt").parent().get(), "a/b");
    checkStr("parent/root", Path("/a").parent().get(), "/");
    checkStr("parent/no slash", Path("file.txt").parent().get(), "");

    checkStr("fileName", Path("a/b/main.cpp").fileName(), "main.cpp");
    checkStr("stem", Path("a/b/main.cpp").stem(), "main");
    checkStr("extension", Path("main.cpp").extension(), ".cpp");
    checkStr("extension/none", Path("Makefile").extension(), "");
    checkStr("extension/dotfile", Path(".gitignore").extension(), "");

    checkStr("withExtension", Path("main.cpp").withExtension(".hpp").get(), "main.hpp");
    checkStr("withExtension/no dot", Path("main.cpp").withExtension("hpp").get(), "main.hpp");
    checkStr("stripExtension", Path("main.cpp").stripExtension().get(), "main");

    checkBool("hasExtension/true", Path("a.cpp").hasExtension(), true);
    checkBool("hasExtension/false", Path("a").hasExtension(), false);
    checkBool("hasExtension/dotfile", Path(".gitignore").hasExtension(), false);

    checkBool("isAbsolute/unix", Path("/usr/bin").isAbsolute(), true);
    checkBool("isAbsolute/windows", Path("C:/Users").isAbsolute(), true);
    checkBool("isAbsolute/false", Path("a/b").isAbsolute(), false);
    checkBool("isRelative", Path("a/b").isRelative(), true);

    {
        const std::vector<std::string> parts = Path("a/b/c.txt").components();
        checkInt("components/count", static_cast<long long>(parts.size()), 3);
        checkStr("components/last", parts.empty() ? std::string() : parts.back(), "c.txt");
    }
    checkInt("size", static_cast<long long>(Path("abc").size()), 3);
    checkBool("empty", Path("").empty(), true);
    checkStr("toString", Path("a/b").toString(), "a/b");

    // ---- asking must NOT change the path ----
    {
        Path p("src/main.cpp");
        checkStr("query/extension", p.extension(), ".cpp");
        checkStr("query/fileName", p.fileName(), "main.cpp");
        checkStr("query/stem", p.stem(), "main");
        checkStr("query/parent", p.parent().get(), "src");
        checkStr("query/path untouched", p.get(), "src/main.cpp");
    }

    // ---- backslash is fixed once, in the constructor ----
    checkStr("ctor/backslash", Path("src\\main.cpp").get(), "src/main.cpp");
    checkStr("ctor/backslash fileName", Path("src\\main.cpp").fileName(), "main.cpp");
    checkStr("ctor/backslash extension", Path("src\\main.cpp").extension(), ".cpp");
    checkStr("set/backslash", Path().set("a\\b").get(), "a/b");
    checkStr("append/backslash", Path("a").append("b\\c").get(), "a/b/c");

    // ---- "C:" alone is not absolute ----
    checkBool("isAbsolute/C:file", Path("C:main.cpp").isAbsolute(), false);
    checkBool("isAbsolute/C:/file", Path("C:/main.cpp").isAbsolute(), true);
    checkBool("isAbsolute/C:\\file", Path("C:\\main.cpp").isAbsolute(), true);

    checkStr("join", Path::join("src", "main.cpp").get(), "src/main.cpp");
    checkStr("join/nested", Path::join("src", "/main.cpp").get(), "src/main.cpp");

    // ---- regression: drive root and double slashes in parent(), ".." stem ----
    checkStr("parent/drive root", Path("C:/a").parent().get(), "C:/");
    checkBool("parent/drive root absolute", Path("C:/a").parent().isAbsolute(), true);
    checkStr("parent/double slash", Path("a//b").parent().get(), "a");
    checkStr("stem/dotdot", Path("..").stem(), "..");
    checkStr("extension/dotdot", Path("..").extension(), "");
    checkStr("stem/dotfile", Path(".gitignore").stem(), ".gitignore");

    // ---- regression: "C:/" ka parent drive root hi hai (khaali nahi) ----
    checkStr("parent/drive root only", Path("C:/").parent().get(), "C:/");
    checkBool("parent/drive root only absolute", Path("C:/").parent().isAbsolute(), true);
    checkStr("parent/drive root double slash", Path("C://").parent().get(), "C:/");
    checkStr("parent/posix root", Path("/").parent().get(), "/");

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
