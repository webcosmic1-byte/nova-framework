// ============================================================
//  nova::Map self-check
// ============================================================

#include <nova/Map.hpp>

#include <cstdio>
#include <string>

using namespace nova;

namespace {

int gPass = 0;
int gFail = 0;
int gNum = 0;

void checkStr(const char* name, const std::string& got, const std::string& expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %s\n", gNum, name, got.c_str());
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got \"%s\", expected \"%s\"\n", gNum, name, got.c_str(), expected.c_str());
    }
}

void checkInt(const char* name, long long got, long long expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %lld\n", gNum, name, got);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got %lld, expected %lld\n", gNum, name, got, expected);
    }
}

void checkBool(const char* name, bool got, bool expected)
{
    ++gNum;
    if (got == expected) {
        ++gPass;
        std::printf("[PASS] %3d  %-30s %s\n", gNum, name, got ? "true" : "false");
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s got %s, expected %s\n", gNum, name,
                    got ? "true" : "false", expected ? "true" : "false");
    }
}

} // namespace

int main()
{
    std::printf("nova::Map self-check\n");
    std::printf("====================\n\n");

    // ---- construction ----
    {
        Map empty;
        checkBool("default isEmpty", empty.isEmpty(), true);
        checkBool("isNotEmpty false", empty.isNotEmpty(), false);
        checkInt("default size", static_cast<long long>(empty.size()), 0);

        Map m = {{"name", "Nova"}, {"port", 8080}};
        checkInt("init list size", static_cast<long long>(m.size()), 2);
        checkInt("count", static_cast<long long>(m.count()), 2);
        checkStr("getString", m.getString("name"), "Nova");
        checkInt("getInt", m.getInt("port"), 8080);
        checkBool("isNotEmpty", m.isNotEmpty(), true);

        Map fromJson = Map::fromJson(Json::object({{"a", 1}, {"b", "x"}}));
        checkInt("fromJson size", static_cast<long long>(fromJson.size()), 2);
        checkInt("fromJson a", fromJson.getInt("a"), 1);
        checkInt("fromJson non-object empty", static_cast<long long>(Map::fromJson(Json(5)).size()), 0);

        Map of = Map::of({{"k", true}});
        checkBool("of", of.getBool("k"), true);

        checkStr("toJson", m.toJson()["name"].asString(), "Nova");
        checkInt("toStdMap size", static_cast<long long>(m.toStdMap().size()), 2);
    }

    // ---- access ----
    {
        Map m = {{"name", "Nova"}, {"port", 8080}, {"ratio", 2.5}, {"debug", true}};
        checkBool("has", m.has("name"), true);
        checkBool("has missing", m.has("nope"), false);
        checkBool("contains", m.contains("port"), true);
        checkStr("get", m.get("name").asString(), "Nova");
        checkStr("get default", m.get("nope", "d").asString(), "d");
        checkInt("getInt", m.getInt("port"), 8080);
        checkInt("getInt missing default", m.getInt("nope", -1), -1);
        checkBool("getDouble", m.getDouble("ratio") == 2.5, true);
        checkBool("getBool", m.getBool("debug"), true);
        checkBool("getBool missing default", m.getBool("nope", true), true);
        checkStr("getString missing", m.getString("nope", "d"), "d");
        checkStr("getString non-string", m.getString("port"), "8080");
        checkInt("getInt string number", Map({{"n", "42"}}).getInt("n"), 42);
        checkBool("getBool string true", Map({{"b", "true"}}).getBool("b"), true);
        checkBool("getBool number 0", Map({{"b", 0}}).getBool("b"), false);
        checkBool("first (sorted: debug)", m.first().toBool(), true);
        checkBool("last (sorted: ratio)", m.last().toDouble() == 2.5, true);
        checkStr("firstKey", m.firstKey().asString(), "debug");
        checkStr("lastKey", m.lastKey().asString(), "ratio");
        checkStr("firstKey empty default", Map().firstKey("none").asString(), "none");
        checkStr("first empty default", Map().first("d").asString(), "d");
    }

    // ---- change ----
    {
        Map m;
        m.set("a", 1).set("b", 2);
        checkInt("set size", static_cast<long long>(m.size()), 2);
        m.setMany({{"c", 3}, {"d", 4}});
        checkInt("setMany size", static_cast<long long>(m.size()), 4);
        m.setMany(Map{{"e", 5}});
        checkInt("setMany Map size", static_cast<long long>(m.size()), 5);
        checkBool("remove", m.remove("a"), true);
        checkBool("remove missing", m.remove("zzz"), false);
        checkInt("size after remove", static_cast<long long>(m.size()), 4);
        m.setDefault("b", 99);
        checkInt("setDefault existing untouched", m.getInt("b"), 2);
        m.setDefault("f", 6);
        checkInt("setDefault adds", m.getInt("f"), 6);
        m.merge(Map{{"g", 7}, {"b", 100}});
        checkInt("merge new", m.getInt("g"), 7);
        checkInt("merge overrides", m.getInt("b"), 100);
        m.update(Map{{"h", 8}});
        checkInt("update", m.getInt("h"), 8);
        m.clear();
        checkBool("clear", m.isEmpty(), true);
    }

    // ---- views ----
    {
        Map m = {{"b", 2}, {"a", 1}, {"c", 3}};
        const auto keys = m.keys();
        checkInt("keys size", static_cast<long long>(keys.size()), 3);
        checkStr("keys sorted", keys[0] + keys[1] + keys[2], "abc");
        checkInt("values size", static_cast<long long>(m.values().size()), 3);
        checkInt("items size", static_cast<long long>(m.items().size()), 3);
        checkStr("items[0] key", m.items()[0].first, "a");
        checkInt("items[0] value", m.items()[0].second.toInt(), 1);
        checkInt("keysSorted size", static_cast<long long>(m.keysSorted().size()), 3);
    }

    // ---- transform ----
    {
        Map m = {{"a", 1}, {"b", 2}, {"c", 3}};
        Map evens = m.filter([](const std::string&, const Json& v) { return v.toInt() % 2 == 0; });
        checkInt("filter size", static_cast<long long>(evens.size()), 1);
        checkInt("filter value", evens.getInt("b"), 2);
        Map odds = m.reject([](const std::string&, const Json& v) { return v.toInt() % 2 == 0; });
        checkInt("reject size", static_cast<long long>(odds.size()), 2);
        Map doubled = m.map([](const std::string&, const Json& v) { return Json(v.toInt() * 2); });
        checkInt("map", doubled.getInt("c"), 6);
        Map only = m.only({"a", "c", "zzz"});
        checkInt("only size", static_cast<long long>(only.size()), 2);
        checkBool("only has a", only.has("a"), true);
        Map except = m.except({"b"});
        checkInt("except size", static_cast<long long>(except.size()), 2);
        checkBool("except removed", except.has("b"), false);
        Map flipped = Map{{"x", "1"}, {"y", "2"}}.flip();
        checkStr("flip", flipped.getString("1"), "x");
        checkInt("flip size", static_cast<long long>(flipped.size()), 2);
        Map asc = m.sortByKeys(true);
        checkStr("sortByKeys asc first", asc.firstKey().asString(), "a");
        Map desc = m.sortByKeys(false);
        checkInt("sortByKeys copy size", static_cast<long long>(desc.size()), 3);   // Map hamesha key se sorted rehta hai
        checkBool("hasValue", m.hasValue(2), true);
        checkBool("hasValue false", m.hasValue(99), false);
        checkStr("keyOf", m.keyOf(3), "c");
        checkStr("keyOf missing", m.keyOf(99), "");
        std::string seen;
        m.each([&](const std::string& k, const Json& v) { seen += k + std::to_string(v.toInt()); });
        checkStr("each", seen, "a1b2c3");
    }

    // ---- compare ----
    checkBool("== same", Map{{"a", 1}} == Map{{"a", 1}}, true);
    checkBool("!= different", Map{{"a", 1}} != Map{{"a", 2}}, true);
    checkBool("!= different size", Map{{"a", 1}} != Map{{"a", 1}, {"b", 2}}, true);

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
