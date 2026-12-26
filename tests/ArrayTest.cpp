// ============================================================
//  nova::Array self-check
// ============================================================

#include <nova/Array.hpp>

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

Array users()
{
    return Array::make({
        Json::object({{"name", "Raj"}, {"age", 30}, {"city", "Delhi"}}),
        Json::object({{"name", "Maya"}, {"age", 25}, {"city", "Mumbai"}}),
        Json::object({{"name", "Kiran"}, {"age", 35}, {"city", "Delhi"}})
    });
}

} // namespace

int main()
{
    std::printf("nova::Array self-check\n");
    std::printf("======================\n\n");

    // ---- construction ----
    {
        Array empty;
        checkInt("default size", static_cast<long long>(empty.size()), 0);
        checkBool("default isEmpty", empty.isEmpty(), true);
        checkBool("isNotEmpty false", empty.isNotEmpty(), false);

        Array a = {1, 2, 3};
        checkInt("init list size", static_cast<long long>(a.size()), 3);
        checkInt("count", static_cast<long long>(a.count()), 3);
        checkInt("length", static_cast<long long>(a.length()), 3);
        checkBool("isNotEmpty", a.isNotEmpty(), true);
        checkStr("toString", a.toString(), "1, 2, 3");
        checkStr("join", a.join("-"), "1-2-3");
        checkStr("implode", a.implode("|"), "1|2|3");

        Array fromJson = Array::fromJson(Json::array({4, 5}));
        checkInt("fromJson size", static_cast<long long>(fromJson.size()), 2);
        checkInt("fromJson[1]", fromJson[1].toInt(), 5);
        checkInt("fromJson on non-array", static_cast<long long>(Array::fromJson(Json(5)).size()), 0);

        Array r = Array::range(1, 5);
        checkStr("range 1..5", r.join(","), "1,2,3,4,5");
        checkStr("range step 2", Array::range(0, 6, 2).join(","), "0,2,4,6");
        checkStr("range desc", Array::range(3, 1, -1).join(","), "3,2,1");
        checkInt("range step 0 empty", static_cast<long long>(Array::range(1, 5, 0).size()), 0);
        checkStr("repeat", Array::repeat("x", 3).join(","), "x,x,x");
        checkStr("fill", Array::fill(0, 2).join(","), "0,0");
        checkInt("toJson is array", Array::fromJson(a.toJson()).size(), 3);
        checkInt("toVector size", static_cast<long long>(a.toVector().size()), 3);
    }

    // ---- access ----
    {
        Array a = {10, 20, 30};
        checkInt("get(1)", a.get(1).toInt(), 20);
        checkInt("get out of range default", a.get(9, Json(-1)).toInt(), -1);
        checkInt("at(2)", a.at(2).toInt(), 30);
        bool threw = false;
        try {
            (void)a.at(5);
        } catch (const std::exception&) {
            threw = true;
        }
        checkBool("at out of range throws", threw, true);
        checkInt("first", a.first().toInt(), 10);
        checkInt("last", a.last().toInt(), 30);
        checkInt("front", a.front().toInt(), 10);
        checkInt("back", a.back().toInt(), 30);
        checkInt("operator[]", a[0].toInt(), 10);
        checkBool("operator[] out of range null", a[9].isNull(), true);
        checkBool("has(2)", a.has(2), true);
        checkBool("has(3)", a.has(3), false);
        checkBool("contains", a.contains(20), true);
        checkBool("contains false", a.contains(99), false);
        checkInt("indexOf", a.indexOf(30), 2);
        checkInt("indexOf missing", a.indexOf(99), -1);
        checkInt("first empty default", Array().first(Json("d")).asString() == "d", 1);
        checkInt("last empty default", Array().last(Json(7)).toInt(), 7);
        Array dup = {1, 2, 1};
        checkInt("lastIndexOf", dup.lastIndexOf(1), 2);
    }

    // ---- change in place ----
    {
        Array a;
        a.push(1).push(2).append(3).pushBack(4);
        checkStr("push/append/pushBack", a.join(","), "1,2,3,4");
        a.prepend(0);
        checkStr("prepend", a.join(","), "0,1,2,3,4");
        checkInt("pop", a.pop().toInt(), 4);
        checkInt("shift", a.shift().toInt(), 0);
        checkStr("after pop/shift", a.join(","), "1,2,3");
        a.unshift(9);
        checkStr("unshift", a.join(","), "9,1,2,3");
        a.insert(2, 7);
        checkStr("insert", a.join(","), "9,1,7,2,3");
        checkBool("remove(0)", a.remove(0), true);
        checkStr("after remove", a.join(","), "1,7,2,3");
        checkBool("remove out of range", a.remove(99), false);
        checkBool("removeValue(7)", a.removeValue(7), true);
        checkStr("after removeValue", a.join(","), "1,2,3");
        checkBool("removeValue missing", a.removeValue(99), false);
        a.set(0, 100);
        checkStr("set", a.join(","), "100,2,3");
        a.set(99, 5);
        checkInt("set out of range ignored", static_cast<long long>(a.size()), 3);
        a.swap(0, 2);
        checkStr("swap", a.join(","), "3,2,100");
        Array spliced = a.splice(1, 2);
        checkStr("splice removed", spliced.join(","), "2,100");
        checkStr("splice left", a.join(","), "3");
        a.resize(3, 0);
        checkStr("resize grow", a.join(","), "3,0,0");
        a.resize(1);
        checkStr("resize shrink", a.join(","), "3");
        a.clear();
        checkBool("clear", a.isEmpty(), true);
    }

    // ---- map / filter / reduce ----
    {
        Array a = {1, 2, 3, 4};
        Array doubled = a.map([](const Json& v) { return Json(v.toInt() * 2); });
        checkStr("map", doubled.join(","), "2,4,6,8");
        Array indexed = a.mapIndexed([](const Json& v, std::size_t i) { return Json(v.toInt() + static_cast<long long>(i)); });
        checkStr("mapIndexed", indexed.join(","), "1,3,5,7");
        checkStr("filter even", a.filter([](const Json& v) { return v.toInt() % 2 == 0; }).join(","), "2,4");
        checkStr("reject even", a.reject([](const Json& v) { return v.toInt() % 2 == 0; }).join(","), "1,3");
        checkInt("reduce sum", a.reduce([](const Json& acc, const Json& v) { return Json(acc.toInt() + v.toInt()); }, Json(0)).toInt(), 10);
        checkBool("every > 0", a.every([](const Json& v) { return v.toInt() > 0; }), true);
        checkBool("every > 2", a.every([](const Json& v) { return v.toInt() > 2; }), false);
        checkBool("some > 3", a.some([](const Json& v) { return v.toInt() > 3; }), true);
        checkBool("some > 9", a.some([](const Json& v) { return v.toInt() > 9; }), false);
        checkBool("none > 9", a.none([](const Json& v) { return v.toInt() > 9; }), true);
        checkInt("find", a.find([](const Json& v) { return v.toInt() > 2; }).toInt(), 3);
        checkInt("find default", a.find([](const Json& v) { return v.toInt() > 99; }, Json(-1)).toInt(), -1);
        checkInt("findIndex", a.findIndex([](const Json& v) { return v.toInt() == 3; }), 2);
        checkInt("findIndex missing", a.findIndex([](const Json& v) { return v.toInt() == 99; }), -1);
        checkInt("firstWhere", a.firstWhere([](const Json& v) { return v.toInt() > 1; }).toInt(), 2);
        checkInt("lastWhere", a.lastWhere([](const Json& v) { return v.toInt() < 4; }).toInt(), 3);

        int count = 0;
        int sum = 0;
        a.each([&](const Json& v) { ++count; sum += v.toInt(); });
        checkInt("each count", count, 4);
        checkInt("each sum", sum, 10);
        long long indexSum = 0;
        a.eachIndexed([&](const Json&, std::size_t i) { indexSum += static_cast<long long>(i); });
        checkInt("eachIndexed", indexSum, 6);
    }

    // ---- objects: pluck / where / sortBy / groupBy ----
    {
        Array u = users();
        checkStr("pluck", u.pluck("name").join(","), "Raj,Maya,Kiran");
        checkInt("where city", static_cast<long long>(u.where("city", "Delhi").size()), 2);
        checkStr("where city names", u.where("city", "Delhi").pluck("name").join(","), "Raj,Kiran");
        checkStr("whereIn", u.whereIn("city", Array{"Mumbai"}).pluck("name").join(","), "Maya");
        checkStr("whereNotIn", u.whereNotIn("city", Array{"Delhi"}).pluck("name").join(","), "Maya");
        checkStr("sortBy age", u.sortBy("age").pluck("name").join(","), "Maya,Raj,Kiran");
        checkStr("sortByDesc age", u.sortByDesc("age").pluck("name").join(","), "Kiran,Raj,Maya");
        checkStr("sortWith", u.sortWith([](const Json& a, const Json& b) {
            return a["name"].asString() > b["name"].asString();
        }).pluck("name").join(","), "Raj,Maya,Kiran");
        const Json grouped = u.groupBy("city");
        checkInt("groupBy Delhi size", static_cast<long long>(grouped["Delhi"].size()), 2);
        checkInt("groupBy Mumbai size", static_cast<long long>(grouped["Mumbai"].size()), 1);
        const Json keyed = u.keyBy("name");
        checkStr("keyBy", keyed["Maya"]["city"].asString(), "Mumbai");
        const Json counted = u.countBy("city");
        checkInt("countBy Delhi", counted["Delhi"].toInt(), 2);
        checkInt("sum age", static_cast<long long>(u.sum("age")), 90);
        checkBool("avg age", u.avg("age") == 30.0, true);
        checkBool("average alias", u.average("age") == 30.0, true);
        checkInt("min age", u.min("age").toInt(), 25);
        checkInt("max age", u.max("age").toInt(), 35);
        checkBool("median age", u.median("age") == 30.0, true);
        checkBool("median even", Array{1, 2, 3, 4}.median() == 2.5, true);
    }

    // ---- sorting / unique / slicing / chunk ----
    {
        Array a = {3, 1, 2, 1};
        checkStr("sortAsc", a.sortAsc().join(","), "1,1,2,3");
        checkStr("sort", a.sort().join(","), "1,1,2,3");
        checkStr("sortDesc", a.sortDesc().join(","), "3,2,1,1");
        checkStr("original unchanged", a.join(","), "3,1,2,1");
        checkStr("reverse", a.reverse().join(","), "1,2,1,3");
        checkStr("unique", a.unique().join(","), "3,1,2");
        Array objs = {Json::object({{"id", 1}, {"v", "a"}}), Json::object({{"id", 1}, {"v", "b"}}), Json::object({{"id", 2}, {"v", "c"}})};
        checkInt("uniqueBy", static_cast<long long>(objs.uniqueBy("id").size()), 2);
        checkStr("slice(1,2)", Array{1, 2, 3, 4, 5}.slice(1, 2).join(","), "2,3");
        checkStr("slice(2)", Array{1, 2, 3, 4, 5}.slice(2).join(","), "3,4,5");
        checkStr("slice out of range", Array{1, 2}.slice(9).join(","), "");
        checkStr("take", Array{1, 2, 3}.take(2).join(","), "1,2");
        checkStr("skip", Array{1, 2, 3}.skip(1).join(","), "2,3");
        Array chunks = Array{1, 2, 3, 4, 5}.chunk(2);
        checkInt("chunk count", static_cast<long long>(chunks.size()), 3);
        checkStr("chunk[0]", Array::fromJson(chunks[0]).join(","), "1,2");
        checkStr("chunk[2]", Array::fromJson(chunks[2]).join(","), "5");
        checkStr("flatten", Array{1, Json::array({2, 3}), 4}.flatten().join(","), "1,2,3,4");
        checkStr("flatMap", Array{1, 2}.flatMap([](const Json& v) { return Json::array({v, v}); }).join(","), "1,1,2,2");
        checkStr("merge", Array{1, 2}.merge(Array{3}).join(","), "1,2,3");
        checkStr("concat", Array{1}.concat(Array{2, 3}).join(","), "1,2,3");
        checkStr("diff", Array{1, 2, 3}.diff(Array{2}).join(","), "1,3");
        checkStr("intersect", Array{1, 2, 3}.intersect(Array{2, 3, 4}).join(","), "2,3");
        checkStr("unionWith", Array{1, 2}.unionWith(Array{2, 3}).join(","), "1,2,3");
        Array z = Array{1, 2}.zip(Array{"a", "b", "c"});
        checkInt("zip size", static_cast<long long>(z.size()), 2);
        checkStr("zip[0]", Array::fromJson(z[0]).join(","), "1,a");
        const auto parts = Array{1, 2, 3, 4}.partition([](const Json& v) { return v.toInt() % 2 == 0; });
        checkStr("partition yes", parts.first.join(","), "2,4");
        checkStr("partition no", parts.second.join(","), "1,3");
        checkInt("sum empty", static_cast<long long>(Array().sum()), 0);
        checkBool("avg empty", Array().avg() == 0.0, true);
        checkBool("min empty null", Array().min().isNull(), true);
        checkBool("max empty null", Array().max().isNull(), true);
    }

    // ---- random ----
    {
        Array a = {1, 2, 3};
        checkBool("random is member", a.contains(a.random()), true);
        checkBool("random empty null", Array().random().isNull(), true);
        Array s = a.sample(2);
        checkInt("sample size", static_cast<long long>(s.size()), 2);
        checkInt("sample more than size", static_cast<long long>(a.sample(99).size()), 3);
        checkInt("shuffle same size", static_cast<long long>(a.shuffle().size()), 3);
        checkStr("shuffle same values", a.shuffle().sortAsc().join(","), "1,2,3");
        checkStr("rotate 1", Array{1, 2, 3}.rotate(1).join(","), "2,3,1");
        checkStr("rotate -1", Array{1, 2, 3}.rotate(-1).join(","), "3,1,2");
        checkStr("rotate 4", Array{1, 2, 3}.rotate(4).join(","), "2,3,1");
        checkStr("rotate empty", Array().rotate(1).join(","), "");
    }

    // ---- compare ----
    checkBool("== same", Array{1, 2} == Array{1, 2}, true);
    checkBool("!= different", Array{1, 2} != Array{2, 1}, true);

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
