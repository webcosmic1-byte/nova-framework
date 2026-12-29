// ============================================================
//  nova::JsonPatch self-check
// ============================================================

#include <nova/Json/Json.hpp>
#include <nova/Json/JsonPatch.hpp>

#include <cstdio>
#include <string>

using nova::Json;
using nova::JsonPatch;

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
        std::printf("[PASS] %3d  %-26s threw as expected\n", gNum, name);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-26s did NOT throw\n", gNum, name);
    }
}

} // namespace

int main()
{
    std::printf("nova::JsonPatch self-check\n");
    std::printf("==========================\n\n");

    checkStr("diff/same", JsonPatch::diff(Json{{"a", 1}}, Json{{"a", 1}}).dump(), "[]");
    checkStr("diff/replace", JsonPatch::diff(Json{{"a", 1}}, Json{{"a", 2}}).dump(),
             "[{\"op\":\"replace\",\"path\":\"/a\",\"value\":2}]");
    checkStr("diff/add", JsonPatch::diff(Json{{"a", 1}}, Json{{"a", 1}, {"b", 2}}).dump(),
             "[{\"op\":\"add\",\"path\":\"/b\",\"value\":2}]");
    checkStr("diff/remove", JsonPatch::diff(Json{{"a", 1}, {"b", 2}}, Json{{"a", 1}}).dump(),
             "[{\"op\":\"remove\",\"path\":\"/b\"}]");

    checkStr("apply/replace", JsonPatch::apply(Json{{"a", 1}}, JsonPatch::diff(Json{{"a", 1}}, Json{{"a", 2}})).dump(),
             "{\"a\":2}");
    checkStr("apply/add", JsonPatch::apply(Json{{"a", 1}},
             Json::parse(R"([{"op":"add","path":"/b","value":2}])")).dump(), "{\"a\":1,\"b\":2}");
    checkStr("apply/remove", JsonPatch::apply(Json{{"a", 1}, {"b", 2}},
             Json::parse(R"([{"op":"remove","path":"/a"}])")).dump(), "{\"b\":2}");
    checkStr("apply/array add", JsonPatch::apply(Json{1, 2},
             Json::parse(R"([{"op":"add","path":"/1","value":9}])")).dump(), "[1,9,2]");

    {
        Json doc{{"a", 1}};
        Json patched = JsonPatch::apply(doc, JsonPatch::diff(doc, Json{{"a", 2}}));
        checkStr("apply does not change document", doc.dump(), "{\"a\":1}");
        checkStr("apply returns new document", patched.dump(), "{\"a\":2}");
    }

    checkStr("mergePatch/replace", JsonPatch::mergePatch(Json{{"a", 1}}, Json{{"a", 2}}).dump(), "{\"a\":2}");
    checkStr("mergePatch/null removes", JsonPatch::mergePatch(Json{{"a", 1}, {"b", 2}}, Json{{"b", nullptr}}).dump(),
             "{\"a\":1}");
    checkStr("mergePatch/adds", JsonPatch::mergePatch(Json{{"a", 1}}, Json{{"c", 3}}).dump(), "{\"a\":1,\"c\":3}");
    checkStr("mergePatch/keeps document", JsonPatch::mergePatch(Json{{"a", 1}}, Json{{"b", 2}}).dump(),
             "{\"a\":1,\"b\":2}");

    checkThrows("apply/bad op", [] {
        JsonPatch::apply(Json{{"a", 1}}, Json::parse(R"([{"op":"nope","path":"/a"}])"));
    });
    checkThrows("apply/missing path", [] {
        JsonPatch::apply(Json{{"a", 1}}, Json::parse(R"([{"op":"remove","path":"/zzz"}])"));
    });

    // ---- regression: ops sequential hain — validation har op ko updated doc par karta hai ----
    // (pehle sab ops original document par check hote the, isliye ye valid patches throw karte the)
    checkStr("apply/sequential add then child add",
             JsonPatch::apply(Json{{"a", 1}},
                              Json::parse(R"([{"op":"add","path":"/b","value":{}},{"op":"add","path":"/b/c","value":2}])"))
                 .dump(),
             "{\"a\":1,\"b\":{\"c\":2}}");
    checkStr("apply/sequential add then replace",
             JsonPatch::apply(Json{{"a", 1}},
                              Json::parse(R"([{"op":"add","path":"/x","value":1},{"op":"replace","path":"/x","value":2}])"))
                 .dump(),
             "{\"a\":1,\"x\":2}");
    checkStr("apply/sequential remove then add",
             JsonPatch::apply(Json{{"a", 1}, {"b", 2}},
                              Json::parse(R"([{"op":"remove","path":"/a"},{"op":"add","path":"/a","value":3}])"))
                 .dump(),
             "{\"a\":3,\"b\":2}");
    checkThrows("apply/sequential bad parent still throws", [] {
        JsonPatch::apply(Json{{"a", 1}}, Json::parse(R"([{"op":"replace","path":"/a/b","value":1}])"));
    });
    checkThrows("apply/sequential missing target still throws", [] {
        JsonPatch::apply(Json{{"a", 1}},
                         Json::parse(R"([{"op":"add","path":"/x","value":1},{"op":"replace","path":"/y","value":2}])"));
    });

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
