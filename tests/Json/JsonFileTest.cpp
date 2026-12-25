// ============================================================
//  nova::JsonFile self-check
// ============================================================

#include <nova/Json/Json.hpp>
#include <nova/Json/JsonFile.hpp>

#include <cstdio>
#include <string>

using nova::Json;
using nova::JsonFile;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

const char* kPath = "nova_jsonfile_test.tmp";

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-24s %s\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-24s got \"%s\", expected \"%s\"\n", gNum, name, got.c_str(), expected.c_str());
    }
}

void checkBool(const char* name, bool got, bool expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-24s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-24s got %s, expected %s\n", gNum, name,
                    got ? "true" : "false", expected ? "true" : "false");
    }
}

template <typename Fn>
void checkThrows(const char* name, Fn fn)
{
    ++gNum;
    bool threw = false;
    try {
        fn();
    } catch (const std::exception&) {
        threw = true;
    }
    if (threw) {
        ++gPass;
        std::printf("[PASS] %3d  %-24s threw as expected\n", gNum, name);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-24s did NOT throw\n", gNum, name);
    }
}

} // namespace

int main()
{
    std::printf("nova::JsonFile self-check\n");
    std::printf("=========================\n\n");

    const Json original{{"name", "nova"}, {"version", 1}, {"tags", Json{"cpp", "json"}}};

    JsonFile::write(kPath, original);
    Json back = JsonFile::read(kPath);
    checkStr("write + read roundtrip", back.dump(), original.dump());
    checkStr("read/nested", back["tags"][1].asString(), "json");

    JsonFile::write(kPath, Json{1, 2, 3}, 0);
    checkStr("write/indent 0", JsonFile::read(kPath).dump(), "[1,2,3]");

    {
        Json out;
        checkBool("tryRead/ok", JsonFile::tryRead(kPath, out), true);
        checkStr("tryRead/out", out.dump(), "[1,2,3]");
        checkBool("tryRead/missing", JsonFile::tryRead("no_such_file_xyz.json", out), false);
    }
    checkThrows("read/missing", [] { JsonFile::read("no_such_file_xyz.json"); });

    // a file with broken JSON -> JsonParseError (a JsonError)
    {
        std::FILE* f = std::fopen(kPath, "wb");
        if (f) {
            std::fputs("{oops", f);
            std::fclose(f);
        }
        checkThrows("read/bad json", [] { JsonFile::read(kPath); });
    }

    checkBool("tryWrite/ok", JsonFile::tryWrite(kPath, Json{{"ok", true}}), true);
    checkBool("tryWrite/bad path", JsonFile::tryWrite("no_such_dir_xyz/out.json", Json{{"a", 1}}), false);

    std::remove(kPath);

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
