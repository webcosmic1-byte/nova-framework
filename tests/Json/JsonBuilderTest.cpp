// ============================================================
//  nova::JsonBuilder self-check
// ============================================================

#include <nova/Json/Json.hpp>
#include <nova/Json/JsonBuilder.hpp>

#include <cstdio>
#include <string>

using nova::Json;
using nova::JsonBuilder;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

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

} // namespace

int main()
{
    std::printf("nova::JsonBuilder self-check\n");
    std::printf("============================\n\n");

    checkStr("default is null", JsonBuilder().build().dump(), "null");

    checkStr("object empty", JsonBuilder::object().build().dump(), "{}");
    checkStr("array empty", JsonBuilder::array().build().dump(), "[]");

    checkStr("set", JsonBuilder::object().set("name", "nova").set("version", 1).build().dump(),
             "{\"name\":\"nova\",\"version\":1}");
    checkStr("add", JsonBuilder::array().add(1).add("two").add(true).build().dump(), "[1,\"two\",true]");
    checkStr("set nested", JsonBuilder::object()
                               .set("user", JsonBuilder::object().set("name", "nova").build())
                               .build().dump(),
             "{\"user\":{\"name\":\"nova\"}}");

    checkStr("remove", JsonBuilder::object().set("a", 1).set("b", 2).remove("a").build().dump(), "{\"b\":2}");
    checkStr("merge", JsonBuilder::object().set("a", 1).merge(Json{{"b", 2}}).build().dump(),
             "{\"a\":1,\"b\":2}");

    {
        JsonBuilder b = JsonBuilder::object().set("a", 1);
        b.get()["b"] = 2;
        checkStr("get mutable", b.build().dump(), "{\"a\":1,\"b\":2}");
    }
    {
        JsonBuilder b = JsonBuilder::array();
        b.add(1);
        checkBool("get const size", b.get().size() == 1, true);
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
