// ============================================================
//  nova::Directory self-check
// ============================================================

#include <nova/File/Directory.hpp>
#include <nova/File/FileSystem.hpp>

#include <cstdio>
#include <string>

using namespace nova;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

const std::string kDir = "nova_dir_test_work";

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
    std::printf("nova::Directory self-check\n");
    std::printf("==========================\n\n");

    FileSystem::removeAll(kDir);

    Directory d(kDir);
    checkBool("exists before create", d.exists(), false);
    checkBool("createAll", d.createAll(), true);
    checkBool("exists after create", d.exists(), true);
    checkBool("isEmpty", d.isEmpty(), true);
    checkInt("count empty", static_cast<long long>(d.count()), 0);

    FileSystem::writeAll(FileSystem::join(kDir, "a.txt"), "aaa");
    FileSystem::writeAll(FileSystem::join(kDir, "b.txt"), "bb");
    FileSystem::createDirectory(FileSystem::join(kDir, "sub"));

    checkBool("isEmpty false", d.isEmpty(), false);
    checkInt("count", static_cast<long long>(d.count()), 3);
    checkInt("fileCount", static_cast<long long>(d.fileCount()), 2);
    checkInt("directoryCount", static_cast<long long>(d.directoryCount()), 1);
    checkInt("entries size", static_cast<long long>(d.entries().size()), 3);
    checkInt("files size", static_cast<long long>(d.files().size()), 2);
    checkInt("subdirectories size", static_cast<long long>(d.subdirectories().size()), 1);
    checkInt("recursiveEntries >= 3", d.recursiveEntries().size() >= 3, true);
    checkInt("entryObjects size", static_cast<long long>(d.entryObjects().size()), 3);
    checkStr("entry name", d.entry("a.txt").name(), "a.txt");
    checkBool("entry exists", d.entry("a.txt").exists(), true);
    checkBool("size > 0", d.size() > 0, true);

    checkBool("remove non-empty fails", d.remove(), false);
    checkBool("removeAll", d.removeAll(), true);
    checkBool("exists after removeAll", d.exists(), false);

    // create (single) on a fresh folder
    FileSystem::createDirectories(kDir);
    Directory d2(kDir + "/one");
    checkBool("create", d2.create(), true);
    checkBool("create again -> false", d2.create(), false);
    checkBool("remove empty", d2.remove(), true);
    checkBool("exists after remove", d2.exists(), false);

    FileSystem::removeAll(kDir);

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
