// ============================================================
//  nova audit regression tests (2026-12-28 bug report)
//  Har check us bug ko pakadta hai jo fix kiya gaya tha.
// ============================================================

#include <nova/Encoding/Base64.hpp>
#include <nova/Encoding/Html.hpp>
#include <nova/Serial/Bson.hpp>
#include <nova/Serial/MessagePack.hpp>
#include <nova/Serial/Cbor.hpp>
#include <nova/Serial/Binary.hpp>
#include <nova/Format/Yaml.hpp>
#include <nova/Format/Toml.hpp>
#include <nova/Format/Csv.hpp>
#include <nova/Format/Uri.hpp>
#include <nova/Format/QueryString.hpp>
#include <nova/Format/Diff.hpp>
#include <nova/Format/Sql.hpp>
#include <nova/Format/Zip.hpp>
#include <nova/Format/Protobuf.hpp>
#include <nova/Json/Json.hpp>
#include <nova/Config.hpp>
#include <nova/Map.hpp>
#include <nova/Argv.hpp>
#include <nova/Version.hpp>
#include <nova/Date.hpp>
#include <nova/Array.hpp>
#include <nova/Math.hpp>
#include <nova/Regex.hpp>
#include <nova/String/StringView.hpp>
#include <nova/Time/Duration.hpp>
#include <nova/Time/Timezone.hpp>
#include <nova/Memory/RingBuffer.hpp>
#include <nova/Memory/ObjectPool.hpp>
#include <nova/Memory/SmallVector.hpp>
#include <nova/Memory/PoolAllocator.hpp>
#include <nova/Memory/ArenaAllocator.hpp>
#include <nova/File/File.hpp>
#include <nova/File/FileWatcher.hpp>
#include <nova/Http/Request.hpp>
#include <nova/View/Template.hpp>
#include <nova/Random.hpp>
#include <nova/Uuid.hpp>
#include <nova/Test.hpp>

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

using namespace nova;

namespace {
struct DtorCounter {
    static int alive;
    DtorCounter() { ++alive; }
    ~DtorCounter() { --alive; }
};
int DtorCounter::alive = 0;
} // namespace

NOVA_TEST_MAIN("nova audit regression")

    // ---- Base64::decodedSize + padding validation ----
    NOVA_CHECK_EQ(Base64::decodedSize("SGVsbG8"), 5);
    NOVA_CHECK_EQ(Base64::decodedSize("nJ8=="), 2);
    NOVA_CHECK_FALSE(Base64::isValid("Zg==="));
    NOVA_CHECK_FALSE(Base64::isValid("===="));
    NOVA_CHECK_FALSE(Base64::isValid("Zg="));

    // ---- BSON array (>=11 elements) round-trip order ----
    {
        Json arr = Json::array();
        for (int i = 0; i < 12; ++i) arr.pushBack(i);
        Json doc = Json::object();
        doc["a"] = arr;
        const Json back = Bson::decode(Bson::encode(doc));
        NOVA_CHECK_EQ(back["a"][10].toInt(), 10);
        NOVA_CHECK_EQ(back["a"][11].toInt(), 11);
        NOVA_CHECK_EQ(back["a"][2].toInt(), 2);
    }

    // ---- RingBuffer: push after pop ----
    {
        RingBuffer<int> rb(2);
        rb.push(1);
        rb.push(2);
        rb.pop();
        rb.push(3);
        rb.pop();
        rb.push(4);
        NOVA_CHECK_EQ(rb.size(), 2);
        NOVA_CHECK_EQ(rb.front(), 3);
        NOVA_CHECK_EQ(rb.back(), 4);
    }

    // ---- ObjectPool: clear() destructors + double destroy ----
    {
        DtorCounter::alive = 0;
        {
            ObjectPool<DtorCounter> pool;
            DtorCounter* a = pool.create();
            DtorCounter* b = pool.create();
            DtorCounter* c = pool.create();
            (void)a;
            (void)c;
            pool.clear();
            NOVA_CHECK_EQ(DtorCounter::alive, 0);
            pool.destroy(b);   // already cleared -> kuch na kare
            NOVA_CHECK_EQ(DtorCounter::alive, 0);
        }
        NOVA_CHECK_EQ(DtorCounter::alive, 0);
    }

    // ---- SmallVector: pop_back on empty heap-backed vector ----
    {
        SmallVector<int, 2> v;
        for (int i = 0; i < 10; ++i) v.push_back(i);
        v.clear();
        v.pop_back();
        NOVA_CHECK_EQ(v.size(), 0u);
    }

    // ---- Zip: crafted local-header offset -> FormatError (pehle segfault) ----
    {
        std::vector<Zip::Entry> es;
        es.push_back({"a.txt", "hello"});
        std::string z = Zip::writeBytes(es);
        const std::size_t cd = z.rfind(std::string("PK\x01\x02", 4));
        z[cd + 42] = static_cast<char>(0xF0);
        z[cd + 43] = static_cast<char>(0xFF);
        z[cd + 44] = static_cast<char>(0xFF);
        z[cd + 45] = static_cast<char>(0xFF);
        NOVA_CHECK_THROWS(Zip::readBytes(z));
    }

    // ---- Zip: CRC verify (corrupt payload -> FormatError) ----
    {
        std::vector<Zip::Entry> es;
        es.push_back({"a.txt", "hello"});
        std::string z = Zip::writeBytes(es);
        z[30 + 5] = static_cast<char>(z[30 + 5] ^ 0x01);   // payload ka pehla byte bigado (name "a.txt" = 5)
        NOVA_CHECK_THROWS(Zip::readBytes(z));
    }

    // ---- Protobuf: 64-bit length wrap -> FormatError ----
    {
        Protobuf::Schema schema;
        schema.fields.push_back({"f", 1, Protobuf::Type::String, false});
        std::string pb;
        pb += static_cast<char>(0x0A);
        for (int i = 0; i < 9; ++i) pb += static_cast<char>(0xFF);
        pb += static_cast<char>(0x01);   // varint 2^64-1
        pb += "abc";
        NOVA_CHECK_THROWS(Protobuf::decode(schema, pb));
    }

    // ---- Cbor: 8-byte length wrap -> FormatError (pehle std::length_error) ----
    {
        std::string cb;
        cb += static_cast<char>(0x5B);
        for (int i = 0; i < 8; ++i) cb += static_cast<char>(0xFF);
        NOVA_CHECK_THROWS(Cbor::decode(cb));
    }

    // ---- MessagePack: truncated input -> FormatError ----
    {
        NOVA_CHECK_THROWS(MessagePack::decode(std::string("\xCD", 1)));
    }

    // ---- BinaryReader: readBytes(SIZE_MAX) -> FormatError ----
    {
        BinaryReader r("hello world");
        r.readBytes(4);
        NOVA_CHECK_THROWS(r.readBytes(static_cast<std::size_t>(-1)));
    }

    // ---- Timezone: fixed() name me minutes; traversal reject ----
    NOVA_CHECK_STR_EQ(Timezone::fixed(330).name(), "UTC+5:30");
    NOVA_CHECK_STR_EQ(Timezone::fixed(0).name(), "UTC+0");
    NOVA_CHECK_THROWS(Timezone::iana("../../../../etc/passwd"));

    // ---- Json::patch: scalar root replace ok; primitive parent -> JsonTypeError ----
    {
        Json scalar(5);
        scalar.patch(Json::parse(R"([{"op":"replace","path":"","value":9}])"));
        NOVA_CHECK_EQ(scalar.toInt(), 9);

        Json doc = Json::parse(R"({"a":"b"})");
        bool threw = false;
        try {
            doc.patch(Json::parse(R"([{"op":"add","path":"/a/b","value":1}])"));
        } catch (const JsonError&) {
            threw = true;
        }
        NOVA_CHECK_TRUE(threw);
    }

    // ---- Yaml: empty container round-trip + "True" quoting ----
    {
        Json y = Json::object();
        y["a"] = Json::object();
        y["b"] = Json::array();
        const Json back = Yaml::parse(Yaml::dump(y));
        NOVA_CHECK_TRUE(back["a"].isObject());
        NOVA_CHECK_TRUE(back["b"].isArray());

        Json s = Json::object();
        s["k"] = "True";
        const Json backS = Yaml::parse(Yaml::dump(s));
        NOVA_CHECK_TRUE(backS["k"].isString());
    }

    // ---- Toml: double precision round-trip + bad \u ----
    {
        Json t = Json::object();
        t["pi"] = 3.141592653589793;
        const Json back = Toml::parse(Toml::dump(t));
        NOVA_CHECK_NEAR(back["pi"].toDouble(), 3.141592653589793, 1e-12);
        NOVA_CHECK_THROWS(Toml::parse("a = \"\\uZZZZ\"\n"));
    }

    // ---- Csv: single-empty-field row round-trip ----
    {
        std::vector<std::vector<std::string>> rows = {{"a"}, {""}, {"b"}};
        const auto back = Csv::parse(Csv::write(rows));
        NOVA_CHECK_EQ(back.size(), 3u);
        NOVA_CHECK_STR_EQ(back[1][0], "");
    }

    // ---- QueryString: malformed % -> FormatError ----
    NOVA_CHECK_THROWS(QueryString::parse("q=100%"));

    // ---- Uri: IPv6 port range + trailing junk ----
    NOVA_CHECK_THROWS(Uri::parse("http://[::1]:99999/"));
    NOVA_CHECK_THROWS(Uri::parse("http://example.com:80abc/"));

    // ---- Diff::merge: unrelated insertions don't conflict; overlap conflicts ----
    {
        bool conflict = false;
        const std::string merged = Diff::merge("a\nb\nc\n", "a\nb\nX\nc\n", "a\nb\nc\nY\n", &conflict);
        NOVA_CHECK_FALSE(conflict);
        NOVA_CHECK_STR_EQ(merged, "a\nb\nX\nc\nY\n");

        bool conflict2 = false;
        Diff::merge("a\nb\nc\nd\ne\n", "A\nB\nC\nD\nE\n", "a\nb\nc\nX\ne\n", &conflict2);
        NOVA_CHECK_TRUE(conflict2);
    }

    // ---- Sql: escape backslash; bad LIMIT -> FormatError ----
    NOVA_CHECK_STR_EQ(Sql::escape("a\\b"), "a\\\\b");
    NOVA_CHECK_THROWS(Sql::parseSelect("SELECT id FROM t LIMIT abc"));

    // ---- Config / Map: out-of-range getInt -> default; getBool default ----
    {
        Config cfg;
        cfg.loadText("{\"port\": 3000000000, \"f\": \"maybe\"}");
        NOVA_CHECK_EQ(cfg.getInt("port", -1), -1);
        NOVA_CHECK_TRUE(cfg.getBool("f", true));

        Map m;
        m.set("n", static_cast<long long>(5000000000LL));
        NOVA_CHECK_EQ(m.getInt("n", -1), -1);
    }

    // ---- Argv: negative number, --name=, intValue trailing junk ----
    {
        Argv a({"prog", "--offset", "-5"});
        NOVA_CHECK_STR_EQ(a.value("offset", "DEF"), "-5");

        Argv b({"prog", "--name="});
        NOVA_CHECK_STR_EQ(b.value("name", "DEF"), "");

        Argv c({"prog", "--port", "9000abc"});
        NOVA_CHECK_EQ(c.intValue("port", -1), -1);
    }

    // ---- Duration: saturating, micro sign, sub-second toString, strict number ----
    {
        NOVA_CHECK_EQ(Duration::days(200000).asNanoseconds(),
                      std::numeric_limits<std::int64_t>::max());
        NOVA_CHECK_NO_THROW(Duration::parse("1\xC2\xB5s"));
        NOVA_CHECK_STR_EQ(Duration::milliseconds(1500).toString(), "1s 500ms");
        NOVA_CHECK_THROWS(Duration::parse("1.2.3s"));
    }

    // ---- Version: bump overflow -> VersionError ----
    NOVA_CHECK_THROWS(Version("2147483647.0.0").bumpMajor());

    // ---- Date: year > 9999 ----
    {
        Date d(2147483647, 8, 1);
        NOVA_CHECK_STR_EQ(d.format("YYYY"), "2147483647");
    }

    // ---- Array::min: missing key ignored ----
    {
        Array a;
        a.push(Json::parse(R"({"age":30})"));
        a.push(Json::parse(R"({"name":"x"})"));
        NOVA_CHECK_EQ(a.min("age").toInt(), 30);
    }

    // ---- Math: harmonic / geometric no overflow ----
    NOVA_CHECK_NEAR(Math(1e200).harmonic(1e200).get(), 1e200, 1e190);
    NOVA_CHECK_NEAR(Math(1e200).geometric(1e200).get(), 1e200, 1e190);

    // ---- Regex: split trailing field; regex_error doesn't escape ----
    {
        const auto parts = Regex(",").split("a,");
        NOVA_CHECK_EQ(parts.size(), 2u);
        NOVA_CHECK_STR_EQ(parts[1], "");
        // galat pattern par throw nahi (pehle std::regex_error bahar nikal jata tha).
        // NOTE: catastrophic backtracking wala pattern ((a+)+$) yahan mat dalo —
        // libstdc++ (Ubuntu GCC) us par complexity limit nahi lagata aur test hang ho jata hai.
        NOVA_CHECK_FALSE(Regex("[unclosed").contains("x"));
        NOVA_CHECK_FALSE(Regex("[unclosed").matches("x"));
    }

    // ---- StringView::substr out of range: data() null nahi ----
    {
        StringView sv("hello");
        NOVA_CHECK_TRUE(sv.substr(99).data() != nullptr);
    }

    // ---- Html::unescape: surrogate / NUL -> U+FFFD ----
    {
        const std::string s = Html::unescape("&#xD800;");
        NOVA_CHECK_EQ(s.size(), 3u);   // EF BF BD
        NOVA_CHECK_EQ(static_cast<unsigned char>(s[0]), 0xEFu);
    }

    // ---- File: rewind after lines() ----
    {
        {
            std::ofstream out("nova_audit_tmp.txt");
            out << "a\nb\nc\n";
        }
        File f("nova_audit_tmp.txt", OpenMode::Read);
        NOVA_CHECK_EQ(f.lines().size(), 3u);
        NOVA_CHECK_NO_THROW(f.rewind());
        std::remove("nova_audit_tmp.txt");
    }

    // ---- FileWatcher: hasChanged doesn't swallow other files' events ----
    {
        { std::ofstream("nova_w1.txt") << "1"; }
        { std::ofstream("nova_w2.txt") << "1"; }
        FileWatcher w;
        w.add("nova_w1.txt");
        w.add("nova_w2.txt");
        { std::ofstream("nova_w2.txt") << "22"; }
        NOVA_CHECK_FALSE(w.hasChanged("nova_w1.txt"));
        NOVA_CHECK_TRUE(w.hasChanged("nova_w2.txt"));   // pehle ye event discard ho jata tha
        std::remove("nova_w1.txt");
        std::remove("nova_w2.txt");
    }

    // ---- PoolAllocator: 8-byte alignment ----
    {
        PoolAllocator pa(12, 4);
        bool aligned = true;
        for (int i = 0; i < 4; ++i) {
            void* p = pa.allocate();
            if (reinterpret_cast<std::uintptr_t>(p) % 8 != 0) aligned = false;
        }
        NOVA_CHECK_TRUE(aligned);
    }

    // ---- ArenaAllocator: non-power-of-two alignment rounds up ----
    {
        ArenaAllocator ar(4096);
        void* p = ar.allocate(4, 3);
        NOVA_CHECK_EQ(reinterpret_cast<std::uintptr_t>(p) % 4, 0u);
    }

    // ---- Request::parse: bare CR / duplicate Content-Length rejected; absolute form query kept ----
    {
        NOVA_CHECK_THROWS(Http::Request::parse("GET / HTTP/1.1\r\nHost: x\r\nX-A: 1\rX-B: 2\r\n\r\n"));
        NOVA_CHECK_THROWS(Http::Request::parse(
            "POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 3\r\nContent-Length: 5\r\n\r\nabc"));
        const Http::Request r = Http::Request::parse("GET http://example.com?x=1 HTTP/1.1\r\nHost: x\r\n\r\n");
        NOVA_CHECK_STR_EQ(r.queryString(), "x=1");
    }

    // ---- Template: out-of-range number literal -> TemplateError ----
    {
        Template t;
        bool threw = false;
        try {
            t.render("{{ 99999999999999999999 }}", Json::object());
        } catch (const TemplateError&) {
            threw = true;
        }
        NOVA_CHECK_TRUE(threw);
    }

    // ---- Random::uuid: still a valid v4 UUID ----
    {
        Random rng;
        const Uuid id = rng.uuid();
        NOVA_CHECK_EQ(static_cast<int>(id.version()), 4);
    }

NOVA_TEST_END()
