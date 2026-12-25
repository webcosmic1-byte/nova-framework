// ============================================================
//  nova::DirectoryIterator self-check
// ============================================================

#include <nova/File/DirectoryIterator.hpp>
#include <nova/File/FileSystem.hpp>

#include <cstdio>
#include <string>

using namespace nova;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

const std::string kDir = "nova_iter_test_work";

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
    std::printf("nova::DirectoryIterator self-check\n");
    std::printf("==================================\n\n");

    FileSystem::removeAll(kDir);
    FileSystem::createDirectories(kDir + "/sub");
    FileSystem::writeAll(kDir + "/a.txt", "a");
    FileSystem::writeAll(kDir + "/b.txt", "b");
    FileSystem::writeAll(kDir + "/sub/c.txt", "c");

    DirectoryIterator it(kDir);
    checkInt("size (non recursive)", static_cast<long long>(it.size()), 3);
    checkBool("hasNext", it.hasNext(), true);
    checkInt("position start", static_cast<long long>(it.position()), 0);
    checkInt("remaining", static_cast<long long>(it.remaining()), 3);

    int n = 0;
    while (it.hasNext()) {
        it.next();
        ++n;
    }
    checkInt("next count", n, 3);
    checkBool("hasNext false at end", it.hasNext(), false);

    it.reset();
    checkInt("after reset position", static_cast<long long>(it.position()), 0);
    checkBool("current is first entry", !it.current().empty(), true);

    int loop = 0;
    for (const std::string& p : DirectoryIterator(kDir)) {
        (void)p;
        ++loop;
    }
    checkInt("range-for count", loop, 3);

    DirectoryIterator rec(kDir, true);
    checkInt("recursive size", static_cast<long long>(rec.size()), 4);

    FileSystem::removeAll(kDir);

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
