// ============================================================
//  nova::TempFile self-check
// ============================================================

#include <nova/File/TempFile.hpp>
#include <nova/File/FileSystem.hpp>

#include <cstdio>
#include <string>

using namespace nova;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-26s %s\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-26s got \"%s\", expected \"%s\"\n", gNum, name, got.c_str(), expected.c_str());
    }
}

void checkInt(const char* name, long long got, long long expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-26s %lld\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-26s got %lld, expected %lld\n", gNum, name, got, expected);
    }
}

void checkBool(const char* name, bool got, bool expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-26s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-26s got %s, expected %s\n", gNum, name,
                    got ? "true" : "false", expected ? "true" : "false");
    }
}

} // namespace

int main()
{
    std::printf("nova::TempFile self-check\n");
    std::printf("=========================\n\n");

    std::string path;

    {
        TempFile t;
        path = t.path();
        checkBool("exists after create", t.exists(), true);
        t.write("hello");
        checkStr("read back", t.read(), "hello");
        checkInt("size", static_cast<long long>(t.size()), 5);
        t.append(" world");
        checkStr("append", t.read(), "hello world");
    }

    checkBool("removed on destruction", FileSystem::exists(path), false);

    {
        TempFile t("nova_keep");
        t.write("keep me");
        const std::string keptPath = t.path();
        t.keep();
        path = keptPath;
    }
    checkBool("keep() keeps the file", FileSystem::exists(path), true);
    FileSystem::remove(path);

    {
        const std::string p1 = TempFile::uniquePath("nova_u");
        const std::string p2 = TempFile::uniquePath("nova_u");
        checkBool("uniquePath differs", p1 != p2, true);
        checkBool("uniquePath has prefix", p1.find("nova_u") != std::string::npos, true);
    }

    {
        TempFile a("nova_m");
        const std::string oldPath = a.path();
        TempFile b(std::move(a));
        checkBool("move: new has path", !b.path().empty(), true);
        checkBool("move: old empty", a.path().empty(), true);
        checkBool("move: file still there", FileSystem::exists(oldPath), true);
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
