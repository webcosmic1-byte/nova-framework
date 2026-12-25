// ============================================================
//  nova::Json self-check
//
//  g++ -std=c++17 -Iinclude tests/Json/JsonTest.cpp src/Json/Json.cpp -o json_test
//  ./json_test
// ============================================================

#include <nova/Json/Json.hpp>
#include <nova/Json/JsonPointer.hpp>

#include <cstdio>
#include <map>
#include <string>
#include <vector>

using nova::Json;
using nova::JsonPointer;
using nova::JsonType;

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

template <typename Error, typename Fn>
void checkThrowsAs(const char* name, Fn fn)
{
    ++gNum;
    bool threw = false;
    try {
        fn();
    } catch (const Error&) {
        threw = true;
    } catch (const std::exception&) {
    }
    if (threw) {
        ++gPass;
        std::printf("[PASS] %3d  %-26s threw the right error\n", gNum, name);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-26s wrong / no exception\n", gNum, name);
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
    std::printf("nova::Json self-check\n");
    std::printf("=====================\n\n");

    // ---------- constructors ----------
    checkStr("ctor/null", Json().dump(), "null");
    checkStr("ctor/nullptr", Json(nullptr).dump(), "null");
    checkStr("ctor/bool", Json(true).dump(), "true");
    checkStr("ctor/int", Json(42).dump(), "42");
    checkStr("ctor/unsigned", Json(7u).dump(), "7");
    checkStr("ctor/long long", Json(123456789012LL).dump(), "123456789012");
    checkStr("ctor/ull", Json(18446744073709551615ULL).dump(), "18446744073709551615");
    checkStr("ctor/double", Json(1.5).dump(), "1.5");
    checkStr("ctor/cstr", Json("nova").dump(), "\"nova\"");
    checkStr("ctor/string", Json(std::string("hi")).dump(), "\"hi\"");
    checkStr("ctor/string_view", Json(std::string_view("sv")).dump(), "\"sv\"");
    checkStr("ctor/init array", Json{1, 2, 3}.dump(), "[1,2,3]");
    checkStr("ctor/init object", Json{{"a", 1}, {"b", 2}}.dump(), "{\"a\":1,\"b\":2}");
    checkStr("ctor/init empty", Json{}.dump(), "null");
    checkStr("ctor/vector", Json(std::vector<Json>{1, 2}).dump(), "[1,2]");
    checkStr("ctor/map", Json(std::map<std::string, Json>{{"k", 1}}).dump(), "{\"k\":1}");
    checkStr("ctor/copy", Json(Json{{"a", 1}}).dump(), "{\"a\":1}");

    {
        Json a{{"a", 1}};
        Json b;
        b = a;
        checkStr("operator=", b.dump(), "{\"a\":1}");
        Json c(std::move(b));
        checkStr("move ctor", c.dump(), "{\"a\":1}");
    }

    // ---------- factories ----------
    checkStr("array()", Json::array().dump(), "[]");
    checkStr("array(init)", Json::array({1, 2}).dump(), "[1,2]");
    checkStr("object()", Json::object().dump(), "{}");
    checkStr("object(init)", Json::object({{"a", 1}}).dump(), "{\"a\":1}");
    checkStr("parse", Json::parse("{\"a\":1}").dump(), "{\"a\":1}");
    checkStr("parse/array", Json::parse("[1,2,3]").dump(), "[1,2,3]");
    checkBool("isValid/ok", Json::isValid("{\"a\":1}"), true);
    checkBool("isValid/bad", Json::isValid("{oops"), false);
    {
        Json out;
        checkBool("tryParse/ok", Json::tryParse("[1]", out), true);
        checkStr("tryParse/out", out.dump(), "[1]");
        checkBool("tryParse/bad", Json::tryParse("{oops", out), false);
    }

    // ---------- type ----------
    checkBool("type()", Json(1).type() == JsonType::NumberInteger, true);
    checkBool("type()/unsigned", Json(1u).type() == JsonType::NumberUnsigned, true);
    checkBool("type()/float", Json(1.5).type() == JsonType::NumberFloat, true);
    checkBool("type()/string", Json("x").type() == JsonType::String, true);
    checkBool("type()/array", Json::array().type() == JsonType::Array, true);
    checkBool("type()/object", Json::object().type() == JsonType::Object, true);
    checkBool("type()/null", Json().type() == JsonType::Null, true);
    checkStr("typeName/int", Json(1).typeName(), "number");
    checkStr("typeName/string", Json("x").typeName(), "string");
    checkStr("typeName/array", Json::array().typeName(), "array");
    checkBool("isNull", Json().isNull(), true);
    checkBool("isBoolean", Json(true).isBoolean(), true);
    checkBool("isNumber", Json(1.5).isNumber(), true);
    checkBool("isNumberInteger", Json(5).isNumberInteger(), true);
    checkBool("isNumberUnsigned", Json(5u).isNumberUnsigned(), true);
    checkBool("isNumberFloat", Json(1.5).isNumberFloat(), true);
    checkBool("isString", Json("x").isString(), true);
    checkBool("isArray", Json::array().isArray(), true);
    checkBool("isObject", Json::object().isObject(), true);
    checkBool("isStructured", Json::object().isStructured(), true);
    checkBool("isPrimitive", Json(1).isPrimitive(), true);
    checkBool("isBinary", Json::binary({1, 2}).isBinary(), true);

    // ---------- size ----------
    checkInt("size/array", static_cast<long long>(Json{1, 2, 3}.size()), 3);
    checkInt("size/object", static_cast<long long>(Json{{"a", 1}}.size()), 1);
    checkBool("empty/array", Json::array().empty(), true);
    checkBool("empty/object", Json::object().empty(), true);
    checkInt("count/key", static_cast<long long>(Json{{"a", 1}}.count("a")), 1);
    checkInt("count/missing", static_cast<long long>(Json{{"a", 1}}.count("b")), 0);

    // ---------- element access ----------
    {
        Json j = Json::object();
        j["name"] = "nova";
        j["version"] = 2;
        checkStr("operator[]/write", j.dump(), "{\"name\":\"nova\",\"version\":2}");
        checkStr("operator[]/read", j["name"].asString(), "nova");
        checkInt("operator[]/read int", j["version"].toInt(), 2);

        j["nested"]["deep"] = true;
        checkBool("operator[]/nested", j["nested"]["deep"].toBool(), true);

        const Json& cj = j;
        checkStr("const operator[]/key", cj["name"].asString(), "nova");
        checkStr("const operator[]/missing", cj["nope"].dump(), "null");

        Json arr = Json::array();
        arr[0] = 10;
        arr[1] = 20;
        checkInt("operator[]/index", arr[0].toInt(), 10);
        checkInt("size after index write", static_cast<long long>(arr.size()), 2);
        checkInt("front", arr.front().toInt(), 10);
        checkInt("back", arr.back().toInt(), 20);
    }
    checkStr("at/key", Json{{"a", 1}}.at("a").dump(), "1");
    checkStr("at/index", Json{7, 8}.at(1).dump(), "8");
    checkThrows("at/missing", [] { Json{{"a", 1}}.at("b"); });
    checkStr("value/key found", Json{{"a", 1}}.value("a", 0).dump(), "1");
    checkStr("value/key missing", Json{{"a", 1}}.value("b", 0).dump(), "0");
    checkStr("value/index found", Json{7, 8}.value(1, 0).dump(), "8");
    checkStr("value/index missing", Json{7, 8}.value(9, 0).dump(), "0");
    checkBool("contains/key", Json{{"a", 1}}.contains("a"), true);
    checkBool("contains/missing", Json{{"a", 1}}.contains("b"), false);
    checkBool("contains/index", Json{1, 2}.contains(1), true);
    checkBool("contains/index out", Json{1, 2}.contains(5), false);
    checkBool("find/found", Json{{"a", 1}}.find("a").has_value(), true);
    checkBool("find/missing", Json{{"a", 1}}.find("z").has_value(), false);
    checkStr("atPointer", Json{{"a", {{"b", 5}}}}.atPointer("/a/b").dump(), "5");
    checkStr("atPointer/array", Json{{"a", {1, 2}}}.atPointer("/a/1").dump(), "2");
    checkBool("containsPointer", Json{{"a", 1}}.containsPointer("/a"), true);

    // ---------- modify ----------
    {
        Json arr = Json::array();
        arr.pushBack(1);
        arr.pushBack("two");
        checkStr("pushBack", arr.dump(), "[1,\"two\"]");
        arr.emplaceBack(3);
        checkStr("emplaceBack", arr.dump(), "[1,\"two\",3]");
        arr.popBack();
        checkStr("popBack", arr.dump(), "[1,\"two\"]");
        arr.insert(1, 9);
        checkStr("insert", arr.dump(), "[1,9,\"two\"]");
        arr.erase(0);
        checkStr("erase/index", arr.dump(), "[9,\"two\"]");
    }
    {
        Json obj{{"a", 1}, {"b", 2}};
        checkInt("erase/key", static_cast<long long>(obj.erase("a")), 1);
        checkStr("erase/key result", obj.dump(), "{\"b\":2}");
        obj.clear();
        checkStr("clear", obj.dump(), "{}");
    }
    {
        Json a{{"x", 1}};
        Json b{{"y", 2}};
        a.swap(b);
        checkStr("swap", a.dump(), "{\"y\":2}");
    }
    {
        Json a{{"a", 1}};
        a.update(Json{{"b", 2}});
        checkStr("update", a.dump(), "{\"a\":1,\"b\":2}");
    }
    {
        Json a{{"a", 1}, {"b", 2}};
        a.mergePatch(Json{{"b", nullptr}, {"c", 3}});
        checkStr("mergePatch", a.dump(), "{\"a\":1,\"c\":3}");
    }
    {
        Json a{{"a", 1}, {"b", 2}};
        Json b{{"a", 1}, {"b", 3}};
        checkStr("diff", a.diff(b).dump(), "[{\"op\":\"replace\",\"path\":\"/b\",\"value\":3}]");
        a.patch(a.diff(b));
        checkStr("patch", a.dump(), "{\"a\":1,\"b\":3}");
    }
    checkStr("flatten", Json{{"a", {{"b", 1}}}, {"c", 2}}.flatten().dump(), "{\"/a/b\":1,\"/c\":2}");
    checkStr("unflatten", Json{{"a", {{"b", 1}}}, {"c", 2}}.flatten().unflatten().dump(), "{\"a\":{\"b\":1},\"c\":2}");

    // ---------- walking ----------
    {
        Json obj{{"a", 1}, {"b", 2}};
        const auto k = obj.keys();
        checkInt("keys/size", static_cast<long long>(k.size()), 2);
        checkStr("keys/first", k.empty() ? "" : k[0], "a");
        const auto v = obj.values();
        checkInt("values/size", static_cast<long long>(v.size()), 2);
        const auto it = obj.items();
        checkInt("items/size", static_cast<long long>(it.size()), 2);
        checkStr("items/key", it.empty() ? "" : it[0].first, "a");
    }
    {
        Json arr{10, 20};
        checkStr("keys/array", arr.keys().empty() ? "" : arr.keys()[1], "1");
        checkInt("values/array", static_cast<long long>(arr.values().size()), 2);
        checkStr("items/array key", arr.items().empty() ? "" : arr.items()[0].first, "0");
    }

    // ---------- text ----------
    checkStr("dump", Json{{"a", 1}}.dump(), "{\"a\":1}");
    checkStr("dump/indent", Json{{"a", 1}}.dump(2), "{\n  \"a\": 1\n}");
    checkStr("toString", Json{1, 2}.toString(), "[1,2]");
    checkStr("dump/ensureAscii", Json("\xC3\xA9").dump(-1, true), "\"\\u00e9\"");

    // ---------- typed access ----------
    checkInt("toInt", Json(42).toInt(), 42);
    checkInt("toLong", Json(123456789012LL).toLong(), 123456789012LL);
    checkBool("toDouble", Json(1.5).toDouble() == 1.5, true);
    checkBool("toBool", Json(true).toBool(), true);
    checkStr("asString", Json("abc").asString(), "abc");
    checkInt("get<int>", Json(7).get<int>(), 7);
    checkStr("get<string>", Json("s").get<std::string>(), "s");
    checkBool("get<bool>", Json(false).get<bool>(), false);
    checkInt("getArray", static_cast<long long>(Json{1, 2}.getArray().size()), 2);
    checkInt("getObject", static_cast<long long>(Json{{"a", 1}}.getObject().size()), 1);
    checkInt("getBinary", static_cast<long long>(Json::binary({1, 2, 3}).getBinary().size()), 3);

    // ---------- compare ----------
    checkBool("operator== true", Json{1, 2} == Json{1, 2}, true);
    checkBool("operator== false", Json{1, 2} == Json{1, 3}, false);
    checkBool("operator!= ", Json{1} != Json{2}, true);
    checkBool("operator<", Json(1) < Json(2), true);
    checkBool("operator<=", Json(2) <= Json(2), true);
    checkBool("operator>", Json(3) > Json(2), true);
    checkBool("operator>=", Json(2) >= Json(2), true);
    checkBool("operator== primitive", Json(5) == Json(5), true);

    // ---------- errors (nlohmann must never leak) ----------
    checkThrows("parse/bad", [] { Json::parse("{oops"); });
    checkThrows("toInt on string", [] { Json("abc").toInt(); });
    checkThrows("asString on number", [] { Json(1).asString(); });
    checkThrows("pushBack on object", [] { Json::object().pushBack(1); });
    checkThrows("update on array", [] { Json{1, 2}.update(Json{3}); });
    checkThrows("at/index out of range", [] { Json{1}.at(5); });

    // ---- iteration (begin / end) ----
    {
        Json arr{10, 20, 30};
        int sum = 0;
        for (auto it = arr.begin(); it != arr.end(); ++it) sum += (*it).toInt();
        checkInt("iterator/sum", sum, 60);

        int count = 0;
        for (nova::JsonRef v : arr) { v = v.toInt() + 1; ++count; }
        checkInt("iterator/range-for count", count, 3);
        checkStr("iterator/write through", arr.dump(), "[11,21,31]");
    }
    {
        Json obj{{"a", 1}, {"b", 2}};
        std::string keys;
        for (auto it = obj.begin(); it != obj.end(); ++it) keys += it.key();
        checkStr("iterator/object keys", keys, "ab");

        int total = 0;
        for (const Json& v : obj) total += v.toInt();      // const Json -> const_iterator
        checkInt("iterator/const values", total, 3);
    }
    {
        Json arr{1, 2};
        auto it = arr.begin();
        it++;
        checkInt("iterator/post-increment", (*it).toInt(), 2);
        checkStr("iterator/array key is empty", arr.begin().key(), "");
    }
    {
        Json empty = Json::array();
        checkBool("iterator/empty begin==end", empty.begin() == empty.end(), true);
    }

    // ---- the error family (JsonError.hpp) ----
    checkThrowsAs<nova::JsonParseError>("JsonParseError", [] { Json::parse("{oops"); });
    checkThrowsAs<nova::JsonTypeError>("JsonTypeError", [] { Json("abc").toInt(); });
    checkThrowsAs<nova::JsonRangeError>("JsonRangeError", [] { Json{{"a", 1}}.at("b"); });
    checkThrowsAs<nova::JsonError>("JsonError (base)", [] { Json(1).asString(); });   // JsonTypeError is a JsonError
    checkThrowsAs<nova::JsonPointerError>("JsonPointerError", [] { JsonPointer("no-slash"); });

    // ---- JsonPointer overloads ----
    {
        Json j = Json::parse(R"({"a":{"b":7}})");
        checkStr("atPointer(JsonPointer)", j.atPointer(JsonPointer("/a/b")).dump(), "7");
        checkBool("containsPointer(JsonPointer)", j.containsPointer(JsonPointer("/a")), true);
    }

    // ---- regression: negative index / insert bounds / toInt overflow ----
    checkThrowsAs<nova::JsonRangeError>("neg index", [] { nova::Json j = nova::Json{1}; j[-1]; });
    checkThrowsAs<nova::JsonRangeError>("insert out of range", [] { nova::Json{1, 2}.insert(99, 7); });
    checkThrowsAs<nova::JsonTypeError>("insert on object", [] { nova::Json::object().insert(0, 1); });
    checkThrowsAs<nova::JsonRangeError>("toInt overflow", [] { Json(123456789012LL).toInt(); });
    checkThrowsAs<nova::JsonRangeError>("toLong overflow", [] { Json(1e300).toLong(); });
    checkThrowsAs<nova::JsonRangeError>("get<int> overflow", [] { Json(1e300).get<int>(); });
    checkInt("get<int> ok", Json(42).get<int>(), 42);

    // ---- regression: pointer errors are nova errors, and atPointer does not create ----
    checkThrowsAs<nova::JsonPointerError>("containsPointer bad text", [] { Json{{"a", 1}}.containsPointer("bad"); });
    checkThrowsAs<nova::JsonPointerError>("atPointer bad text", [] { Json{{"a", 1}}.atPointer("bad"); });
    checkThrowsAs<nova::JsonRangeError>("atPointer missing", [] { Json::object().atPointer("/missing"); });
    {
        Json j = Json::object();
        try { j.atPointer("/missing"); } catch (const std::exception&) {}
        checkStr("atPointer did not create", j.dump(), "{}");
    }

    // ---- regression: dump() wraps the nlohmann error ----
    checkThrowsAs<nova::JsonTypeError>("dump invalid utf8", [] { Json(std::string("\xff", 1)).dump(); });

    // ---- regression: index with unsigned / long works (was ambiguous) ----
    {
        Json arr{10, 20, 30};
        unsigned u = 1;
        long n = 2;
        checkInt("operator[](unsigned)", arr[u].toInt(), 20);
        checkInt("operator[](long)", arr[n].toInt(), 30);
    }

    // ---- regression: emplaceBack returns the new element (Json and JsonRef alike) ----
    {
        Json arr = Json::array();
        checkInt("emplaceBack returns new", arr.emplaceBack(7).toInt(), 7);
        checkInt("JsonRef::emplaceBack returns new", arr.emplaceBack(8).toInt(), 8);
        checkStr("emplaceBack array", arr.dump(), "[7,8]");
    }

    // ---- regression: get<unsigned long long>() handles the full unsigned range ----
    checkBool("get<unsigned long long> max",
              Json(18446744073709551615ULL).get<unsigned long long>() == 18446744073709551615ULL, true);
    checkBool("toULongLong max",
              Json(18446744073709551615ULL).toULongLong() == 18446744073709551615ULL, true);
    checkThrowsAs<nova::JsonRangeError>("toULongLong negative", [] { Json(-1).toULongLong(); });
    checkThrowsAs<nova::JsonRangeError>("get<unsigned> out of range", [] { Json(5000000000LL).get<unsigned>(); });

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
