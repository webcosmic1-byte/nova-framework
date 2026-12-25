// ============================================================
//  nova::JsonPointer self-check
// ============================================================

#include <nova/Json/Json.hpp>
#include <nova/Json/JsonPointer.hpp>

#include <cstdio>
#include <string>
#include <vector>

using nova::Json;
using nova::JsonPointer;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-24s \"%s\"\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-24s got \"%s\", expected \"%s\"\n", gNum, name, got.c_str(), expected.c_str());
    }
}

void checkInt(const char* name, long long got, long long expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-24s %lld\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-24s got %lld, expected %lld\n", gNum, name, got, expected);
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
    std::printf("nova::JsonPointer self-check\n");
    std::printf("============================\n\n");

    checkBool("default isRoot", JsonPointer().isRoot(), true);
    checkStr("default toString", JsonPointer().toString(), "");
    checkInt("default size", static_cast<long long>(JsonPointer().size()), 0);

    checkStr("ctor/path", JsonPointer("/a/b").toString(), "/a/b");
    checkInt("size", static_cast<long long>(JsonPointer("/a/b/0").size()), 3);
    checkBool("isRoot false", JsonPointer("/a").isRoot(), false);

    {
        const auto t = JsonPointer("/users/0/name").tokens();
        checkInt("tokens/count", static_cast<long long>(t.size()), 3);
        checkStr("tokens/0", t.empty() ? "" : t[0], "users");
        checkStr("tokens/1", t.size() < 2 ? "" : t[1], "0");
        checkStr("tokens/2", t.size() < 3 ? "" : t[2], "name");
    }
    {
        const auto t = JsonPointer("/").tokens();
        checkInt("tokens/slash count", static_cast<long long>(t.size()), 1);
        checkStr("tokens/slash empty", t.empty() ? "x" : t[0], "");
    }
    {
        const auto t = JsonPointer("/a~1b/c~0d").tokens();
        checkStr("tokens/escaped slash", t.empty() ? "" : t[0], "a/b");
        checkStr("tokens/escaped tilde", t.size() < 2 ? "" : t[1], "c~d");
    }

    checkStr("back", JsonPointer("/a/b").back().toString(), "/a");
    checkStr("back/to root", JsonPointer("/a").back().toString(), "");
    checkStr("parent", JsonPointer("/a/b").parent().toString(), "/a");
    checkThrows("back/on root", [] { JsonPointer().back(); });

    checkStr("pushBack", JsonPointer("/a").pushBack("b").toString(), "/a/b");
    checkStr("pushBack/on root", JsonPointer().pushBack("a").toString(), "/a");
    checkStr("pushBack/escapes slash", JsonPointer("/a").pushBack("b/c").toString(), "/a/b~1c");
    checkStr("pushBack/escapes tilde", JsonPointer("/a").pushBack("b~c").toString(), "/a/b~0c");

    checkBool("operator== ", JsonPointer("/a/b") == JsonPointer("/a/b"), true);
    checkBool("operator!= ", JsonPointer("/a") != JsonPointer("/b"), true);

    checkThrows("ctor/no slash", [] { JsonPointer("a/b"); });
    checkThrows("ctor/bad escape", [] { JsonPointer("/a/~2"); });
    checkThrows("ctor/trailing tilde", [] { JsonPointer("/a/~"); });

    // ---- with Json ----
    {
        Json j = Json::parse(R"({"users":[{"name":"nova"}]})");
        JsonPointer p("/users/0/name");
        checkStr("Json::atPointer", j.atPointer(p).asString(), "nova");
        checkBool("Json::containsPointer", j.containsPointer(p), true);
        checkBool("Json::containsPointer/miss", j.containsPointer(JsonPointer("/users/9")), false);
        checkStr("Json::operator[] pointer", j[JsonPointer("/users/0/name")].asString(), "nova");
        j.atPointer(JsonPointer("/users/0/name")) = "nova2";
        checkStr("Json::atPointer write", j.atPointer("/users/0/name").asString(), "nova2");
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
