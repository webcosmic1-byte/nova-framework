// ============================================================
//  nova::FileStatus + nova::DirectoryEntry self-check
// ============================================================

#include <nova/File/DirectoryEntry.hpp>
#include <nova/File/FileStatus.hpp>
#include <nova/File/FileSystem.hpp>

#include <cstdio>
#include <string>

using namespace nova;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

const std::string kDir = "nova_status_test_work";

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
    std::printf("nova::FileStatus + DirectoryEntry self-check\n");
    std::printf("============================================\n\n");

    FileSystem::removeAll(kDir);
    FileSystem::createDirectories(kDir);
    const std::string f = FileSystem::join(kDir, "note.txt");
    FileSystem::writeAll(f, "hello");

    // ---- FileStatus ----
    {
        const FileStatus st = FileSystem::status(f);
        checkBool("exists", st.exists(), true);
        checkBool("isRegularFile", st.isRegularFile(), true);
        checkBool("isDirectory", st.isDirectory(), false);
        checkBool("isSymlink", st.isSymlink(), false);
        checkBool("isOther", st.isOther(), false);
        checkInt("size", static_cast<long long>(st.size()), 5);
        checkStr("typeName", st.typeName(), "regular");
        checkStr("permissionsText length", st.permissionsText().size() == 9 ? "9" : "?", "9");
        checkBool("lastWriteTime > 0", st.lastWriteTime() > 0, true);
        checkBool("lastWriteTimeText not empty", !st.lastWriteTimeText().empty(), true);
    }
    {
        const FileStatus dir = FileSystem::status(kDir);
        checkBool("dir isDirectory", dir.isDirectory(), true);
        checkStr("dir typeName", dir.typeName(), "directory");
    }
    {
        const FileStatus none = FileSystem::status(kDir + "/nope");
        checkBool("missing exists", none.exists(), false);
        checkStr("missing typeName", none.typeName(), "none");
    }
    {
        const FileStatus s(FileType::Regular, 0, Perm::OwnerRead | Perm::OwnerWrite, 0, 0);
        checkStr("permissionsText", s.permissionsText(), "rw-------");
        checkBool("hasPerm OwnerRead", hasPerm(s.permissions(), Perm::OwnerRead), true);
        checkBool("hasPerm OwnerExec", hasPerm(s.permissions(), Perm::OwnerExec), false);
    }
    {
        const Perm p = Perm::OwnerRead | Perm::GroupRead;
        checkBool("Perm | and hasPerm", hasPerm(p, Perm::GroupRead), true);
        checkBool("hasPerm false", hasPerm(p, Perm::OthersRead), false);
    }
    {
        const OpenMode m = OpenMode::Read | OpenMode::Binary;
        checkBool("OpenMode | Read", hasFlag(m, OpenMode::Read), true);
        checkBool("OpenMode | Binary", hasFlag(m, OpenMode::Binary), true);
        checkBool("OpenMode | Write", hasFlag(m, OpenMode::Write), false);
        checkBool("CopyOption", hasFlag(CopyOption::OverwriteExisting | CopyOption::Recursive,
                                         CopyOption::Recursive), true);
    }

    // ---- DirectoryEntry ----
    {
        const DirectoryEntry e(f);
        checkStr("entry path", e.path(), f);
        checkStr("entry name", e.name(), "note.txt");
        checkStr("entry stem", e.stem(), "note");
        checkStr("entry extension", e.extension(), ".txt");
        checkStr("entry parentPath", e.parentPath(), kDir);
        checkBool("entry exists", e.exists(), true);
        checkBool("entry isRegularFile", e.isRegularFile(), true);
        checkBool("entry isDirectory", e.isDirectory(), false);
        checkInt("entry size", static_cast<long long>(e.size()), 5);
        checkBool("entry lastWriteTime > 0", e.lastWriteTime() > 0, true);
        checkBool("entry status isRegularFile", e.status().isRegularFile(), true);

        DirectoryEntry d2(kDir);
        checkBool("entry dir isDirectory", d2.isDirectory(), true);
        checkBool("entry == / !=", DirectoryEntry(f) == e, true);
        checkBool("entry != ", DirectoryEntry(f) != d2, true);
    }

    FileSystem::removeAll(kDir);

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
