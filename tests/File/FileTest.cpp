// ============================================================
//  nova::File self-check
// ============================================================

#include <nova/File/File.hpp>
#include <nova/File/FileError.hpp>
#include <nova/File/FileSystem.hpp>

#include <cstdio>
#include <string>
#include <vector>

using namespace nova;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

const std::string kDir = "nova_file_test_work";
const std::string kPath = kDir + "/sample.txt";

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
    std::printf("nova::File self-check\n");
    std::printf("=====================\n\n");

    FileSystem::removeAll(kDir);
    FileSystem::createDirectories(kDir);

    // ---- write ----
    {
        // Binary: Windows text mode "\n" ko "\r\n" bana deta hai, phir 13 bytes ka hisaab bigadta hai
        File f(kPath, OpenMode::Write | OpenMode::Binary);
        checkBool("isOpen", f.isOpen(), true);
        checkStr("path", f.path(), kPath);
        f.write("hello ");
        f.writeLine("world");
        f.writeChar('!');
        f.flush();
        checkInt("tell after write", static_cast<long long>(f.tell()), 13);
        f.close();
        checkBool("isOpen after close", f.isOpen(), false);
    }

    checkStr("written file", FileSystem::readAll(kPath), "hello world\n!");

    // ---- read ----
    {
        File f(kPath);
        checkStr("readLine", f.readLine(), "hello world");
        checkStr("readLine 2", f.readLine(), "!");
        checkBool("getLine at end", f.getLine().has_value(), false);
    }
    {
        File f(kPath);
        checkStr("readAll", f.readAll(), "hello world\n!");
    }
    {
        File f(kPath);
        checkStr("read 5", f.read(5), "hello");
        checkInt("peek", f.peek(), ' ');
        checkStr("readChar", std::string(1, f.readChar()), " ");
        checkStr("read rest", f.read(100), "world\n!");
        checkStr("read at end is empty", f.read(10), "");
    }
    {
        File f(kPath);
        checkInt("readInto", static_cast<long long>(f.readInto(nullptr, 0)), 0);
    }
    {
        File f(kPath);
        const std::vector<std::string> l = f.lines();
        checkInt("lines count", static_cast<long long>(l.size()), 2);
        checkStr("lines 0", l.empty() ? "" : l[0], "hello world");
    }
    {
        File f(kPath);
        int n = 0;
        const std::size_t got = f.forEachLine([&n](const std::string&) { ++n; });
        checkInt("forEachLine", static_cast<long long>(got), 2);
        checkInt("forEachLine n", n, 2);
    }
    {
        File f(kPath);
        const std::vector<std::uint8_t> b = f.readAllBytes();
        checkInt("readAllBytes", static_cast<long long>(b.size()), 13);
        checkInt("readAllBytes first", b.empty() ? -1 : b[0], 'h');
    }
    {
        File f(kPath);
        const std::vector<std::uint8_t> b = f.readBytes(4);
        checkInt("readBytes", static_cast<long long>(b.size()), 4);
    }

    // ---- seek / size / truncate ----
    {
        // Binary: Windows text mode me seekg(1, cur) theek se aage nahi badhta
        File f(kPath, OpenMode::Read | OpenMode::Binary);
        f.seek(6);
        checkStr("seek begin", f.read(5), "world");
        f.seek(1, SeekFrom::Current);
        checkStr("seek current", f.read(1), "!");
        f.seek(-1, SeekFrom::End);
        checkStr("seek end", f.read(1), "!");
        f.rewind();
        checkStr("rewind", f.read(5), "hello");
        checkInt("size", static_cast<long long>(f.size()), 13);
    }
    {
        File f(kPath, OpenMode::Write | OpenMode::Truncate);
        f.write("0123456789");
        f.flush();
        f.truncate(4);
        f.close();
        checkStr("truncate", FileSystem::readAll(kPath), "0123");
    }

    // ---- append ----
    {
        File f(kPath, OpenMode::Append);
        f.write("45");
        f.close();
        checkStr("append mode", FileSystem::readAll(kPath), "012345");
    }

    // ---- binary ----
    {
        const std::string bin = "nova_file_test_work/bin.dat";
        File w(bin, OpenMode::Write | OpenMode::Binary);
        const std::vector<std::uint8_t> data{0, 1, 2, 255};
        w.writeBytes(data);
        w.close();

        File r(bin, OpenMode::Read | OpenMode::Binary);
        const std::vector<std::uint8_t> back = r.readAllBytes();
        checkInt("binary size", static_cast<long long>(back.size()), 4);
        checkInt("binary last byte", back.empty() ? -1 : back[3], 255);
    }

    // ---- move ----
    {
        File a(kPath);
        File b(std::move(a));
        checkBool("move: new open", b.isOpen(), true);
        checkBool("move: old closed", a.isOpen(), false);
    }

    // ---- regression: read(0) after a read must be empty, a directory is not a file ----
    {
        File f(kPath);
        f.read(3);
        checkStr("read(0) after read", f.read(0), "");
        checkInt("readBytes(0) after read", static_cast<long long>(f.readBytes(0).size()), 0);
    }
    checkThrows<FileTypeError>("File on directory", [&] { File f(kDir); });

    // ---- errors ----
    checkThrows<FileNotFoundError>("missing file", [] { File f("no_such_file_xyz.txt"); });
    checkThrows<FileNotFoundError>("readAll missing", [] { FileSystem::readAll("no_such_file_xyz.txt"); });

    FileSystem::removeAll(kDir);

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
