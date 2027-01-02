// ============================================================
//  Core bug-fix regression tests (round 4 — 2027-01-02 report)
//
//  Har NOVA_CHECK yahan ek finding ko cover karta hai:
//   1.  JsonRef raw pointer dangle karta tha (array realloc / owner Json marne par)
//   3.  sanitiseFilename ka 100-char cap long extension par underflow ho jata tha
//   7.  Str::toSnakeCase / toKebabCase acronym boundary par split nahi karte the
//
//  Sab kuch OFFLINE aur in-process hai — koi network, koi external binary nahi.
// ============================================================

#include <nova/Test.hpp>

#include <nova/Json/Json.hpp>
#include <nova/Storage/Upload.hpp>
#include <nova/String/Str.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

using namespace nova;

namespace {

// ------------------------------------------------------------
//  [1] JsonRef — path-based ref, raw pointer nahi
// ------------------------------------------------------------
void testJsonRefSurvivesArrayRealloc()
{
    Json j = Json::array();
    j.pushBack(1);

    JsonRef r = j[0];

    // 100 pushBack — nlohmann ka andar ka vector realloc ho jata hai, purana
    // element pointer mar jata hai. Pehle r = 42 freed memory me likhta tha
    // (j[0] wahi 1 rehta tha) aur r.get() nlohmann ke andar abort kar deta tha.
    for (int i = 0; i < 100; ++i) j.pushBack(i);

    r = 42;
    NOVA_CHECK_EQ(j[0].toInt(), 42);
    NOVA_CHECK_EQ(r.get().toInt(), 42);         // padhna bhi theek (abort nahi)
    NOVA_CHECK_EQ(j.size(), static_cast<std::size_t>(101));

    // insert() bhi reallocate karta hai. Ref apna *path* (index) hi follow karta
    // hai — pehle index 0 par 42 tha, ab insert ke baad index 0 par -1 hai aur
    // 42 index 1 par chala gaya. (Purane raw pointer me ye UB/dangling tha.)
    j.insert(0, -1);
    NOVA_CHECK_EQ(r.get().toInt(), -1);
    NOVA_CHECK_EQ(j[1].toInt(), 42);
}

void testJsonRefSurvivesOwnerDestruction()
{
    std::vector<JsonRef> refs;
    {
        Json j = Json::parse(R"({"a":{"b":1},"list":[10,20,30]})");
        refs.push_back(j["a"]["b"]);
        refs.push_back(j["list"][2]);
    }
    // owner Json mar gaya — phir bhi refs memory-safe hain (shared_ptr owner)
    NOVA_CHECK_EQ(refs[0].get().toInt(), 1);
    NOVA_CHECK_EQ(refs[1].get().toInt(), 30);

    refs[0] = 7;                                // likhna bhi safe
    refs[1] = 99;
    NOVA_CHECK_EQ(refs[0].toInt(), 7);
    NOVA_CHECK_EQ(refs[1].toInt(), 99);
    NOVA_CHECK_TRUE(refs[0].isNumber());
    NOVA_CHECK_EQ(refs[1].get().toInt(), 99);
}

void testJsonRefNestedAccessStillWorks()
{
    Json j = Json::object();
    j["a"]["b"] = 1;                            // nested write, ref chain
    NOVA_CHECK_STR_EQ(j.dump(), R"({"a":{"b":1}})");

    JsonRef a = j["a"];
    a["c"] = "x";
    NOVA_CHECK_STR_EQ(j.dump(), R"({"a":{"b":1,"c":"x"}})");

    NOVA_CHECK_EQ(j["a"]["b"].toInt(), 1);
    NOVA_CHECK_STR_EQ(j.at("a").at("c").asString(), "x");
    NOVA_CHECK_STR_EQ(j.atPointer("/a/c").asString(), "x");

    JsonRef p = j.atPointer("/a/b");
    j["a"]["d"] = 2;                            // parent object me naya key — ref zinda rehta hai
    NOVA_CHECK_EQ(p.toInt(), 1);
    NOVA_CHECK_EQ(j["a"]["d"].toInt(), 2);
}

void testJsonRefAtAndPointerSurvive()
{
    Json j = Json::parse(R"({"arr":[1,2,3],"n":0})");
    JsonRef third = j.at("arr").at(2);
    JsonRef first = j["arr"][0];
    JsonRef byPointer = j.atPointer("/arr/1");

    for (int i = 0; i < 50; ++i) j["arr"].pushBack(i);

    NOVA_CHECK_EQ(third.toInt(), 3);
    NOVA_CHECK_EQ(first.toInt(), 1);
    NOVA_CHECK_EQ(byPointer.toInt(), 2);

    third = 30;
    NOVA_CHECK_EQ(j["arr"][2].toInt(), 30);

    // root pointer "" -> poora document
    JsonRef root = j.atPointer("");
    NOVA_CHECK_EQ(root.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_TRUE(root.isObject());
    NOVA_CHECK_TRUE(root.contains("arr"));
}

void testJsonRefVanishedValueThrows()
{
    // parent se key hata dene par purana ref UB nahi, saaf JsonRangeError deta hai
    Json j = Json::parse(R"({"a":1,"b":2})");
    JsonRef r = j["a"];
    j.erase("a");
    NOVA_CHECK_THROWS(r.toInt());
    NOVA_CHECK_THROWS(r.isNull());

    Json arr = Json::array();
    arr.pushBack(1);
    JsonRef e = arr[0];
    arr.clear();
    NOVA_CHECK_THROWS(e.get());
}

void testJsonIteratorStillWorks()
{
    Json j = Json::parse(R"({"a":1,"b":2,"c":3})");
    std::string keys;
    int sum = 0;
    for (JsonRef v : j) {                       // iterator -> JsonRef
        sum += v.toInt();
    }
    for (auto it = j.begin(); it != j.end(); ++it) {
        keys += it.key();
    }
    NOVA_CHECK_EQ(sum, 6);
    NOVA_CHECK_STR_EQ(keys, "abc");

    // array par iterator, aur realloc ke beech bhi
    Json a = Json::array();
    a.pushBack(1);
    a.pushBack(2);
    auto it = a.begin();
    NOVA_CHECK_EQ((*it).toInt(), 1);
    for (int i = 0; i < 50; ++i) a.pushBack(i);
    NOVA_CHECK_EQ((*it).toInt(), 1);            // ab bhi pehla element
    NOVA_CHECK_TRUE(a.begin() == a.begin());
    NOVA_CHECK_TRUE(a.begin() != a.end());

    // const iteration -> Json copies
    const Json& cj = a;
    int count = 0;
    for (const Json& v : cj) {
        (void)v;
        ++count;
    }
    NOVA_CHECK_EQ(count, 52);
}

void testJsonCopyAndMoveKeepValueSemantics()
{
    Json a = Json::parse(R"({"a":1})");
    Json b = a;                                 // deep copy — shared nahi
    b["a"] = 2;
    NOVA_CHECK_EQ(a["a"].toInt(), 1);
    NOVA_CHECK_EQ(b["a"].toInt(), 2);

    JsonRef ra = a["a"];                        // ref pehle banao
    Json c(std::move(a));                       // move ke baad bhi ref zinda
    NOVA_CHECK_EQ(c["a"].toInt(), 1);
    NOVA_CHECK_EQ(ra.toInt(), 1);
    ra = 5;
    NOVA_CHECK_EQ(c["a"].toInt(), 5);
}

// ------------------------------------------------------------
//  [3] sanitiseFilename — 100-char cap har haalat me
// ------------------------------------------------------------
void testSanitiseFilenameLongExtension()
{
    // 120 x 'a' + "." + 150 x 'b' -> pehle 137 chars aata tha (underflow)
    const std::string longExt = std::string(120, 'a') + "." + std::string(150, 'b');
    const std::string safe = Storage::sanitiseFilename(longExt);
    NOVA_CHECK_LE(safe.size(), static_cast<std::size_t>(100));
    NOVA_CHECK_EQ(safe.size(), static_cast<std::size_t>(100));
    NOVA_CHECK_STR_EQ(safe.substr(0, 83), std::string(83, 'a'));
    NOVA_CHECK_STR_EQ(safe.substr(83), "." + std::string(16, 'b'));
    NOVA_CHECK_TRUE(safe.front() != '.');       // leading dot nahi

    // extension hi 100+ chars: extension 16 par cap hota hai, stem (5 chars) bacha rehta hai
    const std::string hugeExt = std::string(5, 'x') + "." + std::string(200, 'y');
    const std::string safe2 = Storage::sanitiseFilename(hugeExt);
    NOVA_CHECK_LE(safe2.size(), static_cast<std::size_t>(100));
    NOVA_CHECK_STR_EQ(safe2, "xxxxx." + std::string(16, 'y'));
    NOVA_CHECK_TRUE(!safe2.empty());
}

void testSanitiseFilenameNormalCases()
{
    // chhote naam waisa hi
    NOVA_CHECK_STR_EQ(Storage::sanitiseFilename("photo.png"), "photo.png");
    NOVA_CHECK_STR_EQ(Storage::sanitiseFilename("../../etc/passwd"), "passwd");
    NOVA_CHECK_STR_EQ(Storage::sanitiseFilename("a b/c d.png"), "c-d.png");

    // 200 x 'a' + ".png" -> 96 + "." + "png" = 100
    const std::string noExtLong = std::string(200, 'a') + ".png";
    const std::string s1 = Storage::sanitiseFilename(noExtLong);
    NOVA_CHECK_LE(s1.size(), static_cast<std::size_t>(100));
    NOVA_CHECK_STR_EQ(s1, std::string(96, 'a') + ".png");

    // extension ke bina lamba naam -> 100 chars
    const std::string bare = std::string(300, 'z');
    const std::string s2 = Storage::sanitiseFilename(bare);
    NOVA_CHECK_EQ(s2.size(), static_cast<std::size_t>(100));
    NOVA_CHECK_STR_EQ(s2, std::string(100, 'z'));

    // 99 chars — cap se andar, kuch nahi katta
    const std::string justUnder = std::string(95, 'q') + ".jpg";
    NOVA_CHECK_STR_EQ(Storage::sanitiseFilename(justUnder), justUnder);

    // katne ke baad trailing dash nahi bachta (Windows trailing '-'/'..' galat hai)
    const std::string dashAtCut = std::string(82, 'a') + "-" + std::string(50, 'b') + "." +
                                  std::string(30, 'c');
    const std::string s3 = Storage::sanitiseFilename(dashAtCut);
    NOVA_CHECK_LE(s3.size(), static_cast<std::size_t>(100));
    NOVA_CHECK_STR_EQ(s3, std::string(82, 'a') + "." + std::string(16, 'c'));
    NOVA_CHECK_TRUE(s3.back() != '.' && s3.back() != '-');
}

// ------------------------------------------------------------
//  [7] Str::toSnakeCase / toKebabCase — acronym boundary
// ------------------------------------------------------------
void testStrAcronymSplitting()
{
    NOVA_CHECK_STR_EQ(Str("HTTPServer").toSnakeCase().get(), "http_server");
    NOVA_CHECK_STR_EQ(Str("HTTPServer").toKebabCase().get(), "http-server");
    NOVA_CHECK_STR_EQ(Str("XMLHttpRequest").toSnakeCase().get(), "xml_http_request");
    NOVA_CHECK_STR_EQ(Str("XMLHttpRequest").toKebabCase().get(), "xml-http-request");
    NOVA_CHECK_STR_EQ(Str("userID").toSnakeCase().get(), "user_id");
    NOVA_CHECK_STR_EQ(Str("userID").toKebabCase().get(), "user-id");
    NOVA_CHECK_STR_EQ(Str("parseHTMLPage").toSnakeCase().get(), "parse_html_page");

    // purane behaviour wale inputs bilkul waise hi
    NOVA_CHECK_STR_EQ(Str("helloWorld").toSnakeCase().get(), "hello_world");
    NOVA_CHECK_STR_EQ(Str("hello_world Foo").toSnakeCase().get(), "hello_world_foo");
    NOVA_CHECK_STR_EQ(Str("helloWorld Foo").toKebabCase().get(), "hello-world-foo");

    // camel / pascal bhi wahi splitWords use karte hain
    NOVA_CHECK_STR_EQ(Str("HTTPServer").toCamelCase().get(), "httpServer");
    NOVA_CHECK_STR_EQ(Str("HTTPServer").toPascalCase().get(), "HttpServer");
    NOVA_CHECK_STR_EQ(Str("hello_world foo").toCamelCase().get(), "helloWorldFoo");
    NOVA_CHECK_STR_EQ(Str("hello world").toPascalCase().get(), "HelloWorld");

    // poora capital word alag nahi hota
    NOVA_CHECK_STR_EQ(Str("HTTP").toSnakeCase().get(), "http");
    NOVA_CHECK_STR_EQ(Str("A").toSnakeCase().get(), "a");
    NOVA_CHECK_STR_EQ(Str("").toSnakeCase().get(), "");
}

} // namespace

NOVA_TEST_MAIN("Bugfix4CoreTest")

    testJsonRefSurvivesArrayRealloc();
    testJsonRefSurvivesOwnerDestruction();
    testJsonRefNestedAccessStillWorks();
    testJsonRefAtAndPointerSurvive();
    testJsonRefVanishedValueThrows();
    testJsonIteratorStillWorks();
    testJsonCopyAndMoveKeepValueSemantics();
    testSanitiseFilenameLongExtension();
    testSanitiseFilenameNormalCases();
    testStrAcronymSplitting();

NOVA_TEST_END();
