// ============================================================
//  ReflectTest — nova::Reflect + nova::Serialize ke tests
//  (macro reflection, Json round trip, MessagePack/CBOR/binary,
//   versioned envelope, diffFields)
// ============================================================

#include <nova/Json/Json.hpp>
#include <nova/Reflect.hpp>
#include <nova/Serialize.hpp>
#include <nova/Test.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace nova;

// ------------------------------------------------------------
//  Test types — ek namespace ke andar (macro usi namespace me)
// ------------------------------------------------------------
namespace testapp {

struct Item {
    int id = 0;
    std::string name;
    double price = 0.0;
    std::vector<std::string> tags;
};
NOVA_REFLECT(Item, (int, id), (std::string, name), (double, price), (std::vector<std::string>, tags))

// NOTE: jis type me comma hai (std::map<std::string,int>, std::pair<A,B>)
// uske liye pehle alias banana padta hai — preprocessor <> ke andar ke
// comma ko protect nahi karta.
using Counts = std::map<std::string, int>;
using IntStrPair = std::pair<int, std::string>;

struct Nested {
    Item item;
    Counts counts;
    std::optional<int> maybe;
    IntStrPair pair;
    bool flag = false;
    long long big = 0;
};
NOVA_REFLECT(Nested, (Item, item), (Counts, counts), (std::optional<int>, maybe),
             (IntStrPair, pair), (bool, flag), (long long, big))

// nested struct ke andar nested struct (2 level)
struct Cart {
    std::vector<Item> items;
    std::string owner;
};
NOVA_REFLECT(Cart, (std::vector<Item>, items), (std::string, owner))

enum class Color { Red, Green, Blue };
NOVA_ENUM_NAMES(Color, Red, Green, Blue)

struct Painted {
    Color color = Color::Red;
    int shade = 0;
};
NOVA_REFLECT(Painted, (Color, color), (int, shade))

// enum jiske naam register nahi hain (NOVA_ENUM_NAMES nahi) -> Json me number
enum class Mood { Calm = 0, Wild = 1 };

struct Moody {
    Mood mood = Mood::Wild;
};
NOVA_REFLECT(Moody, (Mood, mood))

// Json field passthrough
struct WithJson {
    Json raw;
    int extra = 0;
};
NOVA_REFLECT(WithJson, (Json, raw), (int, extra))

// macro nahi laga -> reflectable nahi
struct Plain {
    int x = 1;
};

} // namespace testapp

// ------------------------------------------------------------
//  Global scope ke types (macro global scope par bhi chalta hai)
// ------------------------------------------------------------
struct Flat {
    int a = 0;
    unsigned int b = 0;
    bool c = false;
    std::string s;
};
NOVA_REFLECT(Flat, (int, a), (unsigned int, b), (bool, c), (std::string, s))

// standard-layout POD: offset check ke liye (offsetof safe hai)
struct Pod {
    int a;
    int b;
    double c;
};
NOVA_REFLECT(Pod, (int, a), (int, b), (double, c))

// NOVA_REFLECT_NS: doosre namespace ke type ko global scope se reflect karna
namespace other {
struct Thing {
    int v = 0;
};
} // namespace other
NOVA_REFLECT_NS(other, Thing, (int, v))

// ---- chhote helpers ----
namespace {

bool throwsReflectError(const std::function<void()>& fn)
{
    try {
        fn();
    } catch (const Reflect::ReflectError&) {
        return true;
    } catch (...) {
        return false;
    }
    return false;
}

} // namespace

// ------------------------------------------------------------
//  Compile time checks (yahan fail hone par build hi nahi hoti)
// ------------------------------------------------------------
static_assert(Reflect::isReflectable<testapp::Item>, "Item reflectable hona chahiye");
static_assert(Reflect::has_fields<testapp::Item>::value, "has_fields<Item> true");
static_assert(Reflect::isReflectable<Flat>, "global scope macro bhi chalta hai");
static_assert(Reflect::isReflectable<other::Thing>, "NOVA_REFLECT_NS chalta hai");
static_assert(!Reflect::isReflectable<testapp::Plain>, "Plain par macro nahi laga");
static_assert(!Reflect::has_fields<testapp::Plain>::value, "has_fields<Plain> false");
static_assert(!Reflect::isReflectable<int>, "int reflectable nahi");
static_assert(Reflect::Meta<testapp::Item>::known(), "Meta<Item>::known()");
static_assert(!Reflect::Meta<testapp::Plain>::known(), "Meta<Plain>::known() false");
// Plain par Reflect::fields<Plain>() call karna compile error deta hai
// (static_assert "is type par NOVA_REFLECT nahi laga hai") — isliye use
// if constexpr se guard karte hain, test compile hota rahe.
static_assert(std::is_base_of<std::runtime_error, Reflect::ReflectError>::value,
              "ReflectError std::runtime_error se aata hai");

NOVA_TEST_MAIN("nova::Reflect + nova::Serialize")
    // ---- 1. field list: naam, order, type name, offset, size ----
    {
        const std::vector<std::string> names = Reflect::fieldNames<testapp::Item>();
        NOVA_CHECK_EQ(names.size(), 4u);
        NOVA_CHECK_STR_EQ(names[0], "id");
        NOVA_CHECK_STR_EQ(names[1], "name");
        NOVA_CHECK_STR_EQ(names[2], "price");
        NOVA_CHECK_STR_EQ(names[3], "tags");
        NOVA_CHECK_EQ(Reflect::fieldCount<testapp::Item>(), 4u);

        NOVA_CHECK_TRUE(Reflect::hasField<testapp::Item>("price"));
        NOVA_CHECK_FALSE(Reflect::hasField<testapp::Item>("nope"));

        const std::vector<Reflect::FieldInfo>& fields = Reflect::fields<testapp::Item>();
        NOVA_CHECK_STR_EQ(fields[0].typeName, "int");
        NOVA_CHECK_STR_EQ(fields[1].typeName, "std::string");
        NOVA_CHECK_STR_EQ(fields[2].typeName, "double");
        NOVA_CHECK_STR_EQ(fields[3].typeName, "std::vector<std::string>");
        NOVA_CHECK_EQ(fields[0].size, sizeof(int));
        NOVA_CHECK_EQ(fields[1].size, sizeof(std::string));
        NOVA_CHECK_EQ(fields[0].offset, 0u);
    }
    // offset: standard-layout struct par offsetof se match karta hai
    {
        const std::vector<Reflect::FieldInfo>& fields = Reflect::fields<Pod>();
        NOVA_CHECK_EQ(fields[0].offset, offsetof(Pod, a));
        NOVA_CHECK_EQ(fields[1].offset, offsetof(Pod, b));
        NOVA_CHECK_EQ(fields[2].offset, offsetof(Pod, c));
        NOVA_CHECK_EQ(fields[2].size, sizeof(double));
    }

    // ---- 2. flat struct: Json round trip ----
    {
        testapp::Item item;
        item.id = 42;
        item.name = "bolt";
        item.price = 19.75;
        item.tags = {"steel", "m6"};

        const Json json = Reflect::toJson(item);
        NOVA_CHECK_TRUE(json.isObject());
        NOVA_CHECK_EQ(json["id"].toInt(), 42);
        NOVA_CHECK_STR_EQ(json["name"].asString(), "bolt");
        NOVA_CHECK_NEAR(json["price"].toDouble(), 19.75, 1e-9);
        NOVA_CHECK_EQ(json["tags"].size(), 2u);
        NOVA_CHECK_STR_EQ(json["tags"][1].asString(), "m6");

        const testapp::Item back = Reflect::fromJson<testapp::Item>(json);
        NOVA_CHECK_EQ(back.id, 42);
        NOVA_CHECK_STR_EQ(back.name, "bolt");
        NOVA_CHECK_NEAR(back.price, 19.75, 1e-9);
        NOVA_CHECK_EQ(back.tags.size(), 2u);
        NOVA_CHECK_STR_EQ(back.tags[0], "steel");
        NOVA_CHECK_TRUE(Serialize::equals(item, back));

        // in-place variant
        testapp::Item inplace;
        Reflect::fromJson(json, inplace);
        NOVA_CHECK_TRUE(Serialize::equals(item, inplace));
    }

    // ---- 3. nested struct + map + optional(null/value) + pair + bool + int64 ----
    {
        testapp::Nested n;
        n.item.id = 7;
        n.item.name = "nut";
        n.item.price = 0.5;
        n.item.tags = {"a"};
        n.counts["x"] = 1;
        n.counts["y"] = 2;
        n.maybe = 99;
        n.pair = {3, "three"};
        n.flag = true;
        n.big = 9000000000LL;

        const Json json = Reflect::toJson(n);
        NOVA_CHECK_EQ(json["maybe"].toInt(), 99);
        NOVA_CHECK_TRUE(json["flag"].toBool());
        NOVA_CHECK_EQ(json["counts"]["y"].toInt(), 2);
        NOVA_CHECK_EQ(json["pair"].size(), 2u);
        NOVA_CHECK_STR_EQ(json["pair"][1].asString(), "three");
        NOVA_CHECK_EQ(json["big"].toLong(), 9000000000LL);
        NOVA_CHECK_EQ(json["item"]["id"].toInt(), 7);

        const testapp::Nested back = Reflect::fromJson<testapp::Nested>(json);
        NOVA_CHECK_TRUE(Serialize::equals(n, back));
        NOVA_CHECK_EQ(back.counts.size(), 2u);
        NOVA_CHECK_EQ(back.counts.at("x"), 1);
        NOVA_CHECK_TRUE(back.maybe.has_value());
        NOVA_CHECK_EQ(*back.maybe, 99);
        NOVA_CHECK_EQ(back.pair.first, 3);
        NOVA_CHECK_STR_EQ(back.pair.second, "three");

        // optional = null
        testapp::Nested empty;
        empty.maybe.reset();
        const Json emptyJson = Reflect::toJson(empty);
        NOVA_CHECK_TRUE(emptyJson["maybe"].isNull());
        const testapp::Nested emptyBack = Reflect::fromJson<testapp::Nested>(emptyJson);
        NOVA_CHECK_FALSE(emptyBack.maybe.has_value());
    }

    // ---- 4. vector<Struct> ----
    {
        testapp::Cart cart;
        cart.owner = "nova";
        testapp::Item a;
        a.id = 1;
        a.name = "one";
        testapp::Item b;
        b.id = 2;
        b.name = "two";
        b.price = 3.5;
        cart.items = {a, b};

        const Json json = Reflect::toJson(cart);
        NOVA_CHECK_EQ(json["items"].size(), 2u);
        NOVA_CHECK_STR_EQ(json["items"][1]["name"].asString(), "two");

        const testapp::Cart back = Reflect::fromJson<testapp::Cart>(json);
        NOVA_CHECK_STR_EQ(back.owner, "nova");
        NOVA_CHECK_EQ(back.items.size(), 2u);
        NOVA_CHECK_STR_EQ(back.items[0].name, "one");
        NOVA_CHECK_NEAR(back.items[1].price, 3.5, 1e-9);
        NOVA_CHECK_TRUE(Serialize::equals(cart, back));

        // khali vector
        testapp::Cart empty;
        const testapp::Cart emptyBack = Reflect::fromJson<testapp::Cart>(Reflect::toJson(empty));
        NOVA_CHECK_TRUE(emptyBack.items.empty());
    }

    // ---- 5. enum (naam register hain / nahi hain) ----
    {
        testapp::Painted p;
        p.color = testapp::Color::Green;
        p.shade = 12;
        const Json json = Reflect::toJson(p);
        NOVA_CHECK_STR_EQ(json["color"].asString(), "Green");
        const testapp::Painted back = Reflect::fromJson<testapp::Painted>(json);
        NOVA_CHECK_TRUE(back.color == testapp::Color::Green);
        NOVA_CHECK_EQ(back.shade, 12);

        // number se bhi aa jata hai
        Json numeric = Json::object();
        numeric["color"] = Json(2);
        numeric["shade"] = Json(5);
        const testapp::Painted fromNumber = Reflect::fromJson<testapp::Painted>(numeric);
        NOVA_CHECK_TRUE(fromNumber.color == testapp::Color::Blue);

        // anjaan naam -> ReflectError
        Json bad = Json::object();
        bad["color"] = Json("Purple");
        NOVA_CHECK_TRUE(throwsReflectError([&]() { Reflect::fromJson<testapp::Painted>(bad); }));

        // naam register nahi hain -> number
        testapp::Moody m;
        m.mood = testapp::Mood::Wild;
        const Json mJson = Reflect::toJson(m);
        NOVA_CHECK_TRUE(mJson["mood"].isNumber());
        NOVA_CHECK_EQ(mJson["mood"].toInt(), 1);
        const testapp::Moody mBack = Reflect::fromJson<testapp::Moody>(mJson);
        NOVA_CHECK_TRUE(mBack.mood == testapp::Mood::Wild);

        // naam register nahi hain par string di gayi -> ReflectError
        Json moodString = Json::object();
        moodString["mood"] = Json("Wild");
        NOVA_CHECK_TRUE(throwsReflectError([&]() { Reflect::fromJson<testapp::Moody>(moodString); }));
    }

    // ---- 6. bool / double / int64 edge values ----
    {
        Flat f;
        f.a = -2147483647 - 1;   // INT_MIN (no overflow in literal)
        f.b = 4294967295u;       // UINT_MAX
        f.c = true;
        f.s = std::string("tab\tnew\nline \"q\" \\ \xc3\xa9");
        const Json json = Reflect::toJson(f);
        const Flat back = Reflect::fromJson<Flat>(json);
        NOVA_CHECK_EQ(back.a, f.a);
        NOVA_CHECK_EQ(back.b, f.b);
        NOVA_CHECK_TRUE(back.c);
        NOVA_CHECK_STR_EQ(back.s, f.s);

        // int64 ke dono kinare
        testapp::Nested n;
        n.big = -9000000000000000000LL;
        NOVA_CHECK_EQ(Reflect::fromJson<testapp::Nested>(Reflect::toJson(n)).big, n.big);
        n.big = 9000000000000000000LL;
        NOVA_CHECK_EQ(Reflect::fromJson<testapp::Nested>(Reflect::toJson(n)).big, n.big);

        // double: chhota / bada / zero
        testapp::Item item;
        item.price = 1e-12;
        NOVA_CHECK_NEAR(Reflect::fromJson<testapp::Item>(Reflect::toJson(item)).price, 1e-12, 1e-18);
        item.price = 1e15;
        NOVA_CHECK_NEAR(Reflect::fromJson<testapp::Item>(Reflect::toJson(item)).price, 1e15, 1.0);
        item.price = 0.0;
        NOVA_CHECK_EQ(Reflect::fromJson<testapp::Item>(Reflect::toJson(item)).price, 0.0);

        // bool false bhi theek
        Flat off;
        off.c = false;
        NOVA_CHECK_FALSE(Reflect::fromJson<Flat>(Reflect::toJson(off)).c);
    }

    // ---- 7. getField / setField ----
    {
        testapp::Item item;
        item.id = 5;
        item.name = "first";

        NOVA_CHECK_EQ(Reflect::getField(item, "id").toInt(), 5);
        NOVA_CHECK_STR_EQ(Reflect::getField(item, "name").asString(), "first");

        Reflect::setField(item, "id", Json(77));
        Reflect::setField(item, "name", Json("second"));
        Reflect::setField(item, "tags", Json::parse(R"(["x","y"])"));
        NOVA_CHECK_EQ(item.id, 77);
        NOVA_CHECK_STR_EQ(item.name, "second");
        NOVA_CHECK_EQ(item.tags.size(), 2u);

        // galat naam -> ReflectError
        NOVA_CHECK_TRUE(throwsReflectError([&]() { Reflect::getField(item, "nope"); }));
        NOVA_CHECK_TRUE(throwsReflectError([&]() { Reflect::setField(item, "nope", Json(1)); }));
        NOVA_CHECK_THROWS(Reflect::getField(item, "nope"));

        // galat type -> ReflectError
        NOVA_CHECK_TRUE(throwsReflectError([&]() { Reflect::setField(item, "id", Json("text")); }));
        NOVA_CHECK_TRUE(throwsReflectError([&]() { Reflect::setField(item, "name", Json(123)); }));
        NOVA_CHECK_TRUE(throwsReflectError([&]() { Reflect::setField(item, "tags", Json(5)); }));
        NOVA_CHECK_TRUE(throwsReflectError([&]() { Reflect::setField(item, "price", Json(true)); }));

        // galti ke baad purani value waisi hi rehni chahiye
        NOVA_CHECK_EQ(item.id, 77);
        NOVA_CHECK_STR_EQ(item.name, "second");
    }

    // ---- 8. missing field = default, unknown key = ignore ----
    {
        Json partial = Json::object();
        partial["name"] = Json("only-name");
        partial["somethingElse"] = Json::parse(R"({"deep":[1,2,3]})");

        const testapp::Item back = Reflect::fromJson<testapp::Item>(partial);
        NOVA_CHECK_STR_EQ(back.name, "only-name");
        NOVA_CHECK_EQ(back.id, 0);
        NOVA_CHECK_EQ(back.price, 0.0);
        NOVA_CHECK_TRUE(back.tags.empty());

        // in-place: missing field purani value rakhta hai
        testapp::Item kept;
        kept.id = 11;
        kept.name = "old";
        Reflect::fromJson(partial, kept);
        NOVA_CHECK_EQ(kept.id, 11);
        NOVA_CHECK_STR_EQ(kept.name, "only-name");

        // null Json -> sab default, koi throw nahi
        const testapp::Item fromNull = Reflect::fromJson<testapp::Item>(Json());
        NOVA_CHECK_EQ(fromNull.id, 0);

        // object ke bajaye array -> ReflectError
        NOVA_CHECK_TRUE(throwsReflectError([&]() { Reflect::fromJson<testapp::Item>(Json::parse("[1,2]")); }));
    }

    // ---- 9. toJson(obj, only) — field subset ----
    {
        testapp::Item item;
        item.id = 3;
        item.name = "sub";
        item.price = 2.0;
        item.tags = {"t"};

        const Json sub = Reflect::toJson(item, {"name", "id"});
        NOVA_CHECK_EQ(sub.size(), 2u);
        NOVA_CHECK_TRUE(sub.contains("id"));
        NOVA_CHECK_TRUE(sub.contains("name"));
        NOVA_CHECK_FALSE(sub.contains("price"));
        NOVA_CHECK_FALSE(sub.contains("tags"));

        // anjaan naam ignore hota hai
        const Json sub2 = Reflect::toJson(item, {"id", "doesNotExist"});
        NOVA_CHECK_EQ(sub2.size(), 1u);
        NOVA_CHECK_EQ(sub2["id"].toInt(), 3);

        // khali list -> khali object
        const Json none = Reflect::toJson(item, {});
        NOVA_CHECK_TRUE(none.isObject());
        NOVA_CHECK_EQ(none.size(), 0u);
    }

    // ---- 10. toJsonString / fromJsonString ----
    {
        testapp::Item item;
        item.id = 9;
        item.name = "str";
        item.price = 1.25;
        item.tags = {"q"};

        const std::string compact = Serialize::toJsonString(item);
        NOVA_CHECK_TRUE(compact.find("\"name\"") != std::string::npos);
        NOVA_CHECK_TRUE(compact.find('\n') == std::string::npos);

        const std::string pretty = Serialize::toJsonString(item, 2);
        NOVA_CHECK_TRUE(pretty.find('\n') != std::string::npos);

        const testapp::Item back = Serialize::fromJsonString<testapp::Item>(pretty);
        NOVA_CHECK_TRUE(Serialize::equals(item, back));
        NOVA_CHECK_TRUE(Serialize::equals(item, Serialize::fromJsonString<testapp::Item>(compact)));

        // galat JSON -> throw
        NOVA_CHECK_THROWS(Serialize::fromJsonString<testapp::Item>("{not json"));
    }

    // ---- 11. MessagePack / CBOR / binary round trip ----
    {
        testapp::Nested n;
        n.item.id = 21;
        n.item.name = "mp";
        n.item.price = 4.5;
        n.item.tags = {"a", "b", "c"};
        n.counts["k"] = 8;
        n.maybe = 4;
        n.pair = {1, "one"};
        n.flag = true;
        n.big = -1234567890123LL;

        const std::string mp = Serialize::toMessagePack(n);
        NOVA_CHECK_TRUE(!mp.empty());
        const testapp::Nested mpBack = Serialize::fromMessagePack<testapp::Nested>(mp);
        NOVA_CHECK_TRUE(Serialize::equals(n, mpBack));
        NOVA_CHECK_STR_EQ(mpBack.item.name, "mp");
        NOVA_CHECK_EQ(mpBack.counts.at("k"), 8);

        const std::string cb = Serialize::toCbor(n);
        NOVA_CHECK_TRUE(!cb.empty());
        const testapp::Nested cbBack = Serialize::fromCbor<testapp::Nested>(cb);
        NOVA_CHECK_TRUE(Serialize::equals(n, cbBack));
        NOVA_CHECK_EQ(cbBack.item.tags.size(), 3u);

        const std::string bin = Serialize::toBinary(n);
        NOVA_CHECK_TRUE(bin.size() > 4u);
        NOVA_CHECK_EQ(static_cast<int>(static_cast<unsigned char>(bin[0])), static_cast<int>('N'));
        const testapp::Nested binBack = Serialize::fromBinary<testapp::Nested>(bin);
        NOVA_CHECK_TRUE(Serialize::equals(n, binBack));
        NOVA_CHECK_EQ(binBack.big, n.big);
        NOVA_CHECK_TRUE(binBack.maybe.has_value());
        NOVA_CHECK_EQ(*binBack.maybe, 4);

        // in-place fromBinary
        testapp::Nested target;
        Serialize::fromBinary(bin, target);
        NOVA_CHECK_TRUE(Serialize::equals(n, target));

        // galat / adhura binary -> ReflectError
        NOVA_CHECK_TRUE(throwsReflectError([&]() { Serialize::fromBinary<testapp::Nested>("junk"); }));
        NOVA_CHECK_TRUE(throwsReflectError([&]() {
            Serialize::fromBinary<testapp::Nested>(bin.substr(0, bin.size() / 2));
        }));
        // MessagePack ke galat bytes -> FormatError (std::runtime_error), koi bhi exception theek
        NOVA_CHECK_THROWS(Serialize::fromMessagePack<testapp::Nested>("\xff\xff"));
        NOVA_CHECK_THROWS(Serialize::fromCbor<testapp::Nested>("\xff\xff\xff"));

        // optional null bhi binary me theek
        testapp::Nested noOptional;
        const testapp::Nested noOptionalBack =
            Serialize::fromBinary<testapp::Nested>(Serialize::toBinary(noOptional));
        NOVA_CHECK_FALSE(noOptionalBack.maybe.has_value());
        NOVA_CHECK_TRUE(Serialize::equals(noOptional, noOptionalBack));
    }

    // ---- 12. versioned envelope ----
    {
        testapp::Item item;
        item.id = 55;
        item.name = "env";
        item.price = 6.0;
        item.tags = {"e"};

        const Json env = Serialize::toEnvelope(item);
        NOVA_CHECK_TRUE(env.isObject());
        NOVA_CHECK_EQ(env["v"].toInt(), 1);
        NOVA_CHECK_TRUE(env["data"].isObject());
        NOVA_CHECK_EQ(env["data"]["id"].toInt(), 55);

        const Json env3 = Serialize::toEnvelope(item, 3);
        NOVA_CHECK_EQ(env3["v"].toInt(), 3);

        int version = -1;
        const testapp::Item back = Serialize::fromEnvelope<testapp::Item>(env, &version);
        NOVA_CHECK_EQ(version, 1);
        NOVA_CHECK_TRUE(Serialize::equals(item, back));

        // plain object bhi chal jata hai (purana data bina envelope)
        const Json plain = Reflect::toJson(item);
        int plainVersion = -1;
        const testapp::Item plainBack = Serialize::fromEnvelope<testapp::Item>(plain, &plainVersion);
        NOVA_CHECK_EQ(plainVersion, 0);
        NOVA_CHECK_TRUE(Serialize::equals(item, plainBack));

        // envelope ke bina bhi (default argument)
        NOVA_CHECK_TRUE(Serialize::equals(item, Serialize::fromEnvelope<testapp::Item>(env)));

        // adhura envelope -> ReflectError (data object nahi hai)
        Json badEnv = Json::object();
        badEnv["v"] = Json(1);
        badEnv["data"] = Json::parse("[1,2,3]");
        // ye plain object ki tarah treat hoga (data object nahi) -> unknown keys ignore
        NOVA_CHECK_TRUE(Serialize::fromEnvelope<testapp::Item>(badEnv).name.empty());
    }

    // ---- 13. equals / diffFields ----
    {
        testapp::Item a;
        a.id = 1;
        a.name = "same";
        a.price = 2.0;
        testapp::Item b = a;
        NOVA_CHECK_TRUE(Serialize::equals(a, b));
        NOVA_CHECK_EQ(Serialize::diffFields(a, b).size(), 0u);

        b.price = 2.5;
        b.name = "diff";
        const std::vector<std::string> diff = Serialize::diffFields(a, b);
        NOVA_CHECK_EQ(diff.size(), 2u);
        NOVA_CHECK_STR_EQ(diff[0], "name");    // declaration order
        NOVA_CHECK_STR_EQ(diff[1], "price");
        NOVA_CHECK_FALSE(Serialize::equals(a, b));

        // nested diff bhi pakda jata hai (field ka poora Json compare hota hai)
        testapp::Cart c1;
        testapp::Cart c2;
        c1.owner = "o";
        c2.owner = "o";
        NOVA_CHECK_TRUE(Serialize::equals(c1, c2));
        testapp::Item only;
        only.id = 4;
        c2.items.push_back(only);
        const std::vector<std::string> cartDiff = Serialize::diffFields(c1, c2);
        NOVA_CHECK_EQ(cartDiff.size(), 1u);
        NOVA_CHECK_STR_EQ(cartDiff[0], "items");
    }

    // ---- 14. Json field passthrough + NOVA_REFLECT_NS ----
    {
        testapp::WithJson w;
        w.raw = Json::parse(R"({"k":[1,2,{"n":true}]})");
        w.extra = 3;
        const testapp::WithJson back = Reflect::fromJson<testapp::WithJson>(Reflect::toJson(w));
        NOVA_CHECK_TRUE(back.raw.isObject());
        NOVA_CHECK_EQ(back.raw["k"][2]["n"].toBool(), true);
        NOVA_CHECK_EQ(back.extra, 3);

        other::Thing t;
        t.v = 8;
        const Json tJson = Reflect::toJson(t);
        NOVA_CHECK_EQ(tJson["v"].toInt(), 8);
        NOVA_CHECK_EQ(Reflect::fromJson<other::Thing>(tJson).v, 8);
        NOVA_CHECK_STR_EQ(Reflect::fieldNames<other::Thing>()[0], "v");
    }

    // ---- 15. non-reflected type: trait se pata chalta hai (compile error nahi) ----
    {
        NOVA_CHECK_FALSE(Reflect::isReflectable<testapp::Plain>);
        NOVA_CHECK_FALSE(Reflect::Meta<testapp::Plain>::known());
        if constexpr (Reflect::isReflectable<testapp::Plain>) {
            // yahan kabhi nahi aate — Plain par NOVA_REFLECT nahi laga
            NOVA_CHECK_MSG(false, "Plain reflectable nahi hona chahiye tha");
        } else {
            NOVA_CHECK_TRUE(true);
        }
    }

    // ---- 16. Serialize::toJson / fromJson alias layer ----
    {
        testapp::Item item;
        item.id = 12;
        item.name = "alias";
        const Json j = Serialize::toJson(item);
        NOVA_CHECK_EQ(j["id"].toInt(), 12);
        const testapp::Item back = Serialize::fromJson<testapp::Item>(j);
        NOVA_CHECK_STR_EQ(back.name, "alias");
        NOVA_CHECK_EQ(Serialize::toJson(item, {"id"}).size(), 1u);
    }
NOVA_TEST_END()
