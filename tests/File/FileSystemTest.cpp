// ============================================================
//  nova::FileSystem self-check
// ============================================================

#include <nova/File/FileSystem.hpp>
#include <nova/File/FileError.hpp>

#include <cstdio>
#include <string>
#include <vector>

using namespace nova;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

const std::string kDir = "nova_fs_test_work";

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

template <typename Error, typename Fn>
void checkThrows(const char* name, Fn fn)
{
    ++gNum;
    bool threw = false;
    try {
        fn();
    } catch (const Error&) {
        threw = true;
    } catch (...) {
    }
    if (threw) {
        ++gPass;
        std::printf("[PASS] %3d  %-26s threw the right error\n", gNum, name);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-26s wrong / no exception\n", gNum, name);
    }
}

} // namespace

int main()
{
    std::printf("nova::FileSystem self-check\n");
    std::printf("===========================\n\n");

    FileSystem::removeAll(kDir);
    FileSystem::createDirectories(kDir);

    const std::string f1 = FileSystem::join(kDir, "a.txt");
    const std::string f2 = FileSystem::join(kDir, "b.txt");
    const std::string sub = FileSystem::join(kDir, "sub");

    // ---- write / read ----
    FileSystem::writeAll(f1, "one\ntwo\nthree\n");
    checkStr("readAll", FileSystem::readAll(f1), "one\ntwo\nthree\n");
    checkInt("lineCount", static_cast<long long>(FileSystem::lineCount(f1)), 3);
    checkStr("readFirstLine", FileSystem::readFirstLine(f1), "one");
    checkStr("readLastLine", FileSystem::readLastLine(f1), "three");
    {
        const auto l = FileSystem::readLines(f1);
        checkInt("readLines count", static_cast<long long>(l.size()), 3);
        checkStr("readLines[1]", l.size() < 2 ? "" : l[1], "two");
    }
    {
        const auto b = FileSystem::readBytes(f1);
        checkInt("readBytes", static_cast<long long>(b.size()), 14);
    }
    FileSystem::appendAll(f1, "four\n");
    checkStr("appendAll", FileSystem::readAll(f1), "one\ntwo\nthree\nfour\n");
    FileSystem::appendLine(f1, "five");
    checkInt("appendLine", static_cast<long long>(FileSystem::lineCount(f1)), 5);

    FileSystem::writeLines(f2, {"x", "y"});
    checkStr("writeLines", FileSystem::readAll(f2), "x\ny\n");

    // ---- exists / type ----
    checkBool("exists", FileSystem::exists(f1), true);
    checkBool("exists/missing", FileSystem::exists(kDir + "/nope.txt"), false);
    checkBool("isFile", FileSystem::isFile(f1), true);
    checkBool("isFile/dir", FileSystem::isFile(kDir), false);
    checkBool("isDirectory", FileSystem::isDirectory(kDir), true);
    checkBool("isSymlink/file", FileSystem::isSymlink(f1), false);
    checkBool("isReadable", FileSystem::isReadable(f1), true);
    checkBool("isWritable", FileSystem::isWritable(f1), true);
    checkBool("isEmpty/file", FileSystem::isEmpty(f1), false);

    // ---- metadata ----
    checkInt("size", static_cast<long long>(FileSystem::size(f1)), static_cast<long long>(FileSystem::readAll(f1).size()));
    checkBool("lastWriteTime > 0", FileSystem::lastWriteTime(f1) > 0, true);
    checkBool("lastWriteTimeText not empty", !FileSystem::lastWriteTimeText(f1).empty(), true);
    checkBool("permissionsText length", FileSystem::permissionsText(f1).size() == 9, true);
    {
        const FileStatus st = FileSystem::status(f1);
        checkBool("status isRegularFile", st.isRegularFile(), true);
        checkInt("status size", static_cast<long long>(st.size()), static_cast<long long>(FileSystem::size(f1)));
        checkStr("status typeName", st.typeName(), "regular");
        const FileStatus missing = FileSystem::status(kDir + "/nope.txt");
        checkBool("status missing exists", missing.exists(), false);
        checkStr("status missing typeName", missing.typeName(), "none");
    }
    checkBool("hardLinkCount >= 1", FileSystem::hardLinkCount(f1) >= 1, true);
    checkBool("equivalent same file", FileSystem::equivalent(f1, f1), true);

    // ---- directories ----
    FileSystem::createDirectory(sub);
    checkBool("createDirectory", FileSystem::isDirectory(sub), true);
    FileSystem::createDirectories(FileSystem::join(kDir, "deep/a/b"));
    checkBool("createDirectories", FileSystem::isDirectory(FileSystem::join(kDir, "deep/a/b")), true);
    checkInt("entryCount", static_cast<long long>(FileSystem::entryCount(kDir)), 4);
    checkInt("listFiles", static_cast<long long>(FileSystem::listFiles(kDir).size()), 2);
    checkInt("listDirectories", static_cast<long long>(FileSystem::listDirectories(kDir).size()), 2);
    checkBool("listRecursive >= 5", FileSystem::listRecursive(kDir).size() >= 5, true);
    checkBool("directorySize >= size(f1)", FileSystem::directorySize(kDir) >= FileSystem::size(f1), true);

    // ---- copy / rename / remove ----
    const std::string f3 = FileSystem::join(kDir, "c.txt");
    FileSystem::copyFile(f1, f3);
    checkStr("copyFile", FileSystem::readAll(f3), FileSystem::readAll(f1));
    checkThrows<FileExistsError>("copyFile exists", [&] { FileSystem::copyFile(f1, f3); });
    FileSystem::copyFile(f1, f3, CopyOption::OverwriteExisting);

    const std::string f4 = FileSystem::join(kDir, "d.txt");
    FileSystem::rename(f3, f4);
    checkBool("rename: old gone", FileSystem::exists(f3), false);
    checkBool("rename: new there", FileSystem::exists(f4), true);

    FileSystem::move(f4, f3);
    checkBool("move", FileSystem::exists(f3), true);

    FileSystem::copyDirectory(sub, FileSystem::join(kDir, "sub_copy"), CopyOption::Recursive);
    checkBool("copyDirectory", FileSystem::isDirectory(FileSystem::join(kDir, "sub_copy")), true);

    FileSystem::remove(f3);
    checkBool("remove file", FileSystem::exists(f3), false);
    FileSystem::removeAll(FileSystem::join(kDir, "sub_copy"));
    checkBool("removeAll", FileSystem::exists(FileSystem::join(kDir, "sub_copy")), false);

    // ---- create / touch ----
    const std::string f5 = FileSystem::join(kDir, "created.txt");
    FileSystem::create(f5);
    checkBool("create", FileSystem::exists(f5), true);
    checkInt("create empty", static_cast<long long>(FileSystem::size(f5)), 0);
    checkThrows<FileExistsError>("create exists", [&] { FileSystem::create(f5); });
    FileSystem::touch(f5);
    checkBool("touch", FileSystem::exists(f5), true);

    // ---- paths ----
    checkStr("fileName", FileSystem::fileName("a/b/c.txt"), "c.txt");
    checkStr("stem", FileSystem::stem("a/b/c.txt"), "c");
    checkStr("extension", FileSystem::extension("a/b/c.txt"), ".txt");
    checkStr("parentPath", FileSystem::parentPath("a/b/c.txt"), "a/b");
    checkStr("join", FileSystem::join("a", "b.txt"), "a/b.txt");
    checkStr("join parts", FileSystem::join(std::vector<std::string>{"a", "b", "c.txt"}), "a/b/c.txt");
    checkStr("normalize", FileSystem::normalize("a/./b/../c"), "a/c");
#if defined(_WIN32)
    checkBool("isAbsolutePath", FileSystem::isAbsolutePath("C:/tmp"), true);
#else
    checkBool("isAbsolutePath", FileSystem::isAbsolutePath("/tmp"), true);
#endif
    checkBool("isRelativePath", FileSystem::isRelativePath("tmp/x"), true);
    checkBool("currentPath not empty", !FileSystem::currentPath().empty(), true);
    checkBool("tempPath not empty", !FileSystem::tempPath().empty(), true);
    checkBool("absolute not empty", !FileSystem::absolute(".").empty(), true);
    checkBool("canonical", !FileSystem::canonical(kDir).empty(), true);

    // ---- permissions ----
    FileSystem::setPermissions(f5, Perm::OwnerRead | Perm::OwnerWrite);
    checkBool("setPermissions", hasPerm(FileSystem::permissions(f5), Perm::OwnerRead), true);
#if !defined(_WIN32)
    // Windows par sirf read-only flag hota hai — exec bit ka concept nahi
    FileSystem::addPermission(f5, Perm::OwnerExec);
    checkBool("addPermission", hasPerm(FileSystem::permissions(f5), Perm::OwnerExec), true);
    FileSystem::removePermission(f5, Perm::OwnerExec);
    checkBool("removePermission", !hasPerm(FileSystem::permissions(f5), Perm::OwnerExec), true);
#endif

    // ---- disk space ----
    checkBool("spaceCapacity > 0", FileSystem::spaceCapacity(kDir) > 0, true);
    checkBool("spaceAvailable >= 0", FileSystem::spaceAvailable(kDir) >= 0, true);

    // ---- errors ----
    checkThrows<FileNotFoundError>("size missing", [] { FileSystem::size("no_such_file_xyz.txt"); });
    checkThrows<FileTypeError>("readAll(dir)", [&] { FileSystem::readAll(kDir); });
    checkThrows<FileTypeError>("readLines(dir)", [&] { FileSystem::readLines(kDir); });

    FileSystem::removeAll(kDir);

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
