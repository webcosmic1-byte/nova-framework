// ============================================================
//  nova::Format / Serial / Encoding — regression tests
//  (format.md review ke 28 findings ke liye)
// ============================================================

#include <nova/Format.hpp>
#include <nova/Serial.hpp>
#include <nova/Encoding.hpp>
#include <nova/Test.hpp>

#include <string>
#include <vector>

using namespace nova;

namespace {

std::string repeated(const std::string& unit, int count)
{
    std::string out;
    for (int i = 0; i < count; ++i) out += unit;
    return out;
}

// BSON document: 4-byte LE size + elements + NUL
std::string bsonWrap(const std::string& inner)
{
    const std::size_t size = 4 + 1 + 2 + inner.size() + 1;   // size + type + "a\0" + inner + NUL
    std::string out(4, '\0');
    out[0] = static_cast<char>(size & 0xFF);
    out[1] = static_cast<char>((size >> 8) & 0xFF);
    out[2] = static_cast<char>((size >> 16) & 0xFF);
    out[3] = static_cast<char>((size >> 24) & 0xFF);
    out += static_cast<char>(0x03);   // nested document
    out += "a";
    out += '\0';
    out += inner;
    out += '\0';
    return out;
}

std::string tarOctal(std::uint64_t value, std::size_t width)
{
    std::string out(width, '0');
    out[width - 1] = '\0';
    std::size_t pos = width - 1;
    while (value > 0 && pos > 0) {
        out[--pos] = static_cast<char>('0' + (value & 7u));
        value >>= 3;
    }
    return out;
}

} // namespace

NOVA_TEST_MAIN("nova::Format / Serial / Encoding bugfix regression")

    // ---- 1. decoder nesting depth limit (Cbor / MessagePack / Bson) ----
    {
        const std::string deepCbor = repeated(std::string(1, static_cast<char>(0x81)), 400) +
                                     std::string(1, static_cast<char>(0x00));
        NOVA_CHECK_THROWS(Cbor::decode(deepCbor));

        const std::string deepMp = repeated(std::string(1, static_cast<char>(0x91)), 400) +
                                   std::string(1, static_cast<char>(0x00));
        NOVA_CHECK_THROWS(MessagePack::decode(deepMp));

        std::string doc(5, '\0');
        doc[0] = static_cast<char>(5);
        for (int i = 0; i < 400; ++i) doc = bsonWrap(doc);
        NOVA_CHECK_THROWS(Bson::decode(doc));

        // thodi gehri nesting valid rehni chahiye
        std::string shallow = repeated(std::string(1, static_cast<char>(0x81)), 5) +
                              std::string(1, static_cast<char>(0x00));
        NOVA_CHECK_NO_THROW(Cbor::decode(shallow));
    }

    // ---- 2. Uri IPv6 host ke brackets wapas ----
    {
        const Uri uri = Uri::parse("http://[::1]:8080/x");
        NOVA_CHECK_STR_EQ(uri.host, "::1");
        NOVA_CHECK_STR_EQ(uri.authority(), "[::1]:8080");
        NOVA_CHECK_STR_EQ(uri.toString(), "http://[::1]:8080/x");
        const Uri again = Uri::parse(uri.toString());
        NOVA_CHECK_STR_EQ(again.host, "::1");
        NOVA_CHECK_EQ(again.port, 8080);
        NOVA_CHECK_STR_EQ(again.path, "/x");
    }

    // ---- 3 / 4 / 13. Protobuf: uint64, wire type, negative double ----
    {
        Protobuf::Schema schema;
        schema.fields.push_back(Protobuf::Field{"id", 1, Protobuf::Type::UInt64, false});
        schema.fields.push_back(Protobuf::Field{"name", 2, Protobuf::Type::String, false});
        schema.fields.push_back(Protobuf::Field{"s", 3, Protobuf::Type::SInt64, false});

        // UInt64 >= 2^63 unsigned hi rahe (pehle -1 ban jata tha)
        std::string bytes;
        bytes += static_cast<char>(1 << 3);   // field 1, wire type 0
        bytes += repeated(std::string(1, static_cast<char>(0xFF)), 9);
        bytes += static_cast<char>(0x01);     // varint = 2^64 - 1
        const Json decoded = Protobuf::decode(schema, bytes);
        NOVA_CHECK_TRUE(decoded["id"].isNumberUnsigned());
        const unsigned long long got = decoded["id"].toULongLong();
        NOVA_CHECK_TRUE(got == 18446744073709551615ULL);

        // field 2 (String) par varint wire type -> FormatError
        std::string badWire;
        badWire += static_cast<char>((2 << 3) | 0);   // field 2, wire type 0 (String ke liye galat)
        badWire += static_cast<char>(0x03);
        NOVA_CHECK_THROWS(Protobuf::decode(schema, badWire));

        // signed field par negative double -> sahi -5 encode ho
        Json msg = Json::object();
        msg["id"] = 1;
        msg["name"] = "x";
        msg["s"] = -5.0;
        const std::string enc = Protobuf::encode(schema, msg);
        const Json back = Protobuf::decode(schema, enc);
        NOVA_CHECK_TRUE(back["s"].toLong() == -5);

        // unsigned field par negative double -> FormatError (pehle UB tha)
        Json neg = Json::object();
        neg["id"] = -5.0;
        neg["name"] = "x";
        neg["s"] = 0;
        NOVA_CHECK_THROWS(Protobuf::encode(schema, neg));
    }

    // ---- 5 / 14 / 27. Cbor: negative overflow, uint64, map key ----
    {
        std::string neg(1, static_cast<char>(0x3B));
        neg += repeated(std::string(1, static_cast<char>(0xFF)), 8);
        NOVA_CHECK_THROWS(Cbor::decode(neg));   // v > INT64_MAX -> FormatError

        std::string big(1, static_cast<char>(0x1B));
        big += repeated(std::string(1, static_cast<char>(0xFF)), 8);
        const Json v = Cbor::decode(big);
        NOVA_CHECK_TRUE(v.isNumberUnsigned());
        NOVA_CHECK_TRUE(v.toULongLong() == 18446744073709551615ULL);

        // non-string map key -> FormatError (Json type error nahi)
        std::string mapKey(1, static_cast<char>(0xA1));
        mapKey += static_cast<char>(0x01);
        mapKey += static_cast<char>(0x02);
        NOVA_CHECK_THROWS(Cbor::decode(mapKey));

        // MessagePack 0xCF (uint64) bhi unsigned
        std::string mp(1, static_cast<char>(0xCF));
        mp += repeated(std::string(1, static_cast<char>(0xFF)), 8);
        const Json mv = MessagePack::decode(mp);
        NOVA_CHECK_TRUE(mv.isNumberUnsigned());
        NOVA_CHECK_TRUE(mv.toULongLong() == 18446744073709551615ULL);

        // MessagePack fixmap non-string key
        std::string mpMap;
        mpMap += static_cast<char>(0x81);
        mpMap += static_cast<char>(0x01);
        mpMap += static_cast<char>(0x02);
        NOVA_CHECK_THROWS(MessagePack::decode(mpMap));
    }

    // ---- 6 / 7. numeric character references ----
    {
        const XmlNode a = Xml::parse("<a>&#x41zzz;</a>");
        NOVA_CHECK_STR_EQ(a.text, "&#x41zzz;");
        const XmlNode b = Xml::parse("<a>&#12abc;</a>");
        NOVA_CHECK_STR_EQ(b.text, "&#12abc;");
        const XmlNode c = Xml::parse("<a>&# 65;</a>");
        NOVA_CHECK_STR_EQ(c.text, "&# 65;");
        const XmlNode d = Xml::parse("<a>&#+65;</a>");
        NOVA_CHECK_STR_EQ(d.text, "&#+65;");
        const XmlNode ok = Xml::parse("<a>&#x41;</a>");
        NOVA_CHECK_STR_EQ(ok.text, "A");

        // NUL aur surrogate -> U+FFFD (invalid UTF-8 / NUL byte nahi)
        const XmlNode nul = Xml::parse("<a>&#0;</a>");
        NOVA_CHECK_STR_EQ(nul.text, "\xEF\xBF\xBD");
        NOVA_CHECK_TRUE(nul.text.find('\0') == std::string::npos);
        const XmlNode sur = Xml::parse("<a>&#xD800;</a>");
        NOVA_CHECK_STR_EQ(sur.text, "\xEF\xBF\xBD");

        // HtmlParser bhi wahi rules
        const HtmlNode h1 = HtmlParser::parse("<p>&#x41zzz;</p>");
        const std::vector<HtmlNode> h1p = HtmlParser::query(h1, "p");
        NOVA_CHECK_EQ(h1p.size(), 1u);
        NOVA_CHECK_STR_EQ(h1p[0].innerText(), "&#x41zzz;");
        const HtmlNode h2 = HtmlParser::parse("<p>&#0;</p>");
        const std::vector<HtmlNode> h2p = HtmlParser::query(h2, "p");
        NOVA_CHECK_STR_EQ(h2p[0].innerText(), "\xEF\xBF\xBD");
        const HtmlNode h3 = HtmlParser::parse("<p>&#xD800;</p>");
        const std::vector<HtmlNode> h3p = HtmlParser::query(h3, "p");
        NOVA_CHECK_STR_EQ(h3p[0].innerText(), "\xEF\xBF\xBD");
    }

    // ---- 8 / 25 / 26. Toml ----
    {
        NOVA_CHECK_THROWS(Toml::parse("x = 0x1G"));
        NOVA_CHECK_THROWS(Toml::parse("x = 0b12"));
        NOVA_CHECK_THROWS(Toml::parse("x = 0o8"));
        NOVA_CHECK_THROWS(Toml::parse("x = 1__2"));
        NOVA_CHECK_THROWS(Toml::parse("x = _1"));
        NOVA_CHECK_NO_THROW(Toml::parse("x = 0x1F"));
        NOVA_CHECK_NO_THROW(Toml::parse("x = 1_000"));

        // akela CR line terminator
        const Json cr = Toml::parse("a = 1\r");
        NOVA_CHECK_TRUE(cr["a"].toLong() == 1);

        // inf/nan double rehte hain aur dump->parse type nahi badalta
        const Json inf = Toml::parse("x = inf");
        NOVA_CHECK_TRUE(inf["x"].isNumber());
        NOVA_CHECK_TRUE(inf["x"].toDouble() > 1e308);
        const std::string dumped = Toml::dump(inf);
        const Json again = Toml::parse(dumped);
        NOVA_CHECK_TRUE(again["x"].isNumber());
        NOVA_CHECK_TRUE(again["x"].toDouble() > 1e308);
    }

    // ---- 9. Yaml flow scalars me ':' ----
    {
        const Json seq = Yaml::parse("[http://example.com]");
        NOVA_CHECK_TRUE(seq.size() == 1u);
        NOVA_CHECK_STR_EQ(seq[0].asString(), "http://example.com");

        // nested flow map (top-level "{...}" block-mapping path se parse hota hai)
        const Json m1 = Yaml::parse("a: {url: http://x}");
        NOVA_CHECK_STR_EQ(m1["a"]["url"].asString(), "http://x");

        const Json m2 = Yaml::parse("a: {time: 12:30}");
        NOVA_CHECK_STR_EQ(m2["a"]["time"].asString(), "12:30");
    }

    // ---- 10 / 11. Ini key quoting + quoted key me '=' ----
    {
        Ini ini;
        ini.set("", "a#b", "v");
        ini.set("", "c=d", "v2");
        ini.set("", " spaced ", "v3");
        const std::string dumped = ini.dump();
        const Ini back = Ini::parse(dumped);
        NOVA_CHECK_STR_EQ(back.get("", "a#b"), "v");
        NOVA_CHECK_STR_EQ(back.get("", "c=d"), "v2");
        NOVA_CHECK_STR_EQ(back.get("", " spaced "), "v3");

        const Ini quoted = Ini::parse("\"a=b\" = 1\n");
        NOVA_CHECK_STR_EQ(quoted.get("", "a=b"), "1");
    }

    // ---- 12. Xml::select @attr / text() ----
    {
        const XmlNode root = Xml::parse("<books><book id=\"1\"><title>A</title></book>"
                                        "<book id=\"2\"><title>B</title></book></books>");
        NOVA_CHECK_THROWS(Xml::select(root, "/books/book/@id"));
        NOVA_CHECK_THROWS(Xml::select(root, "/books/book/title/text()"));

        const std::vector<std::string> ids = Xml::selectText(root, "/books/book/@id");
        NOVA_CHECK_EQ(ids.size(), 2u);
        NOVA_CHECK_STR_EQ(ids[0], "1");
        NOVA_CHECK_STR_EQ(ids[1], "2");

        const std::vector<std::string> titles = Xml::selectText(root, "/books/book/title/text()");
        NOVA_CHECK_EQ(titles.size(), 2u);
        NOVA_CHECK_STR_EQ(titles[0], "A");
        const std::vector<XmlNode> books = Xml::select(root, "/books/book");
        NOVA_CHECK_EQ(books.size(), 2u);
    }

    // ---- 15. Diff::unified har hunk ka trailing context rakhe ----
    {
        std::string oldText;
        std::string newText;
        for (int i = 1; i <= 40; ++i) {
            const std::string line = "line" + std::to_string(i) + "\n";
            oldText += line;
            newText += (i == 5 || i == 30) ? "changed" + std::to_string(i) + "\n" : line;
        }
        const std::string patch = Diff::unified(oldText, newText, "a", "b", 3);
        // do hunk hone chahiye, aur pehle hunk me trailing context lines honi chahiye
        const std::size_t first = patch.find("@@ -");
        const std::size_t second = patch.find("@@ -", first + 4);
        NOVA_CHECK_TRUE(second != std::string::npos);
        const std::string firstHunk = patch.substr(first, second - first);
        NOVA_CHECK_TRUE(firstHunk.find(" line8\n") != std::string::npos);
        // patch wapas apply ho jaye
        const std::string applied = Diff::apply(oldText, patch);
        NOVA_CHECK_STR_EQ(applied, newText);
    }

    // ---- 16. Csv trailing blank line ----
    {
        const auto rows = Csv::parse("a,b\n1,2\n\n");
        NOVA_CHECK_EQ(rows.size(), 2u);
        NOVA_CHECK_STR_EQ(rows[1][1], "2");

        // lone "\n" abhi bhi ek khaali row deta hai (write({{""}}) round-trip)
        const auto single = Csv::parse("\n");
        NOVA_CHECK_EQ(single.size(), 1u);
        NOVA_CHECK_STR_EQ(single[0][0], "");
    }

    // ---- 18. Tar octal field leading space ----
    {
        std::vector<Tar::Entry> entries;
        entries.push_back(Tar::Entry{"f.txt", "abcd"});
        std::string tar = Tar::writeBytes(entries);

        // size field (offset 124, 12 byte) ko space-padded banao: "          4\0"
        for (std::size_t k = 0; k < 12; ++k) tar[124 + k] = ' ';
        tar[124 + 10] = '4';
        tar[124 + 11] = '\0';
        // checksum recompute (checksum field spaces maan kar)
        for (std::size_t k = 0; k < 8; ++k) tar[148 + k] = ' ';
        unsigned int sum = 0;
        for (std::size_t k = 0; k < 512; ++k) sum += static_cast<unsigned char>(tar[k]);
        const std::string cs = tarOctal(sum, 7) + " ";
        for (std::size_t k = 0; k < 8; ++k) tar[148 + k] = cs[k];

        const std::vector<Tar::Entry> back = Tar::readBytes(tar);
        NOVA_CHECK_EQ(back.size(), 1u);
        NOVA_CHECK_STR_EQ(back[0].data, "abcd");
    }

    // ---- 19 / 21. Zip size check + inflate output limit ----
    {
        std::vector<Zip::Entry> entries;
        entries.push_back(Zip::Entry{"a.txt", std::string(4096, 'z')});
        std::string zip = Zip::writeBytes(entries);
        const std::size_t cd = zip.find(std::string("\x50\x4b\x01\x02", 4));
        NOVA_CHECK_TRUE(cd != std::string::npos);

        std::string patched = zip;
        for (std::size_t k = 0; k < 4; ++k) patched[cd + 24 + k] = '\0';   // uncompressed size = 0
        NOVA_CHECK_THROWS(Zip::readBytes(patched));

        // declared size chhota -> inflate output limit hi rokta hai
        std::string patched2 = zip;
        patched2[cd + 24] = static_cast<char>(10);
        patched2[cd + 25] = 0;
        patched2[cd + 26] = 0;
        patched2[cd + 27] = 0;
        NOVA_CHECK_THROWS(Zip::readBytes(patched2));

        const std::vector<Zip::Entry> ok = Zip::readBytes(zip);
        NOVA_CHECK_EQ(ok.size(), 1u);
        NOVA_CHECK_EQ(ok[0].data.size(), 4096u);
    }

    // ---- 22. Base64 alphabet strictness ----
    {
        NOVA_CHECK_FALSE(Base64::isValid("ab-_"));
        NOVA_CHECK_TRUE(Base64::isValid("ab+/"));
        NOVA_CHECK_TRUE(Base64Url::isValid("ab-_"));
        NOVA_CHECK_TRUE(Base64Url::isValid("ab+/"));   // Base64Url lenient rehta hai (documented)
        NOVA_CHECK_THROWS(Base64::decode("ab-_"));
    }

    // ---- 23. Punycode overflow detection ----
    {
        NOVA_CHECK_THROWS(Punycode::decode("a-9999999999999"));
        NOVA_CHECK_NO_THROW(Punycode::decode("mnchen-3ya"));
    }

    // ---- 24. Sql quoted identifier keyword nahi banta ----
    {
        const Sql::Select sel = Sql::parseSelect("SELECT a AS \"from\" FROM t");
        NOVA_CHECK_EQ(sel.columns.size(), 1u);
        NOVA_CHECK_STR_EQ(sel.columns[0].alias, "from");
        NOVA_CHECK_STR_EQ(sel.table, "t");

        const Sql::Update upd = Sql::parseUpdate("UPDATE t SET \"set\" = 1");
        NOVA_CHECK_EQ(upd.assignments.size(), 1u);
        NOVA_CHECK_STR_EQ(upd.assignments[0].first, "set");

        // quoted "*" ko star na maano
        const Sql::Select star = Sql::parseSelect("SELECT \"*\" FROM t");
        NOVA_CHECK_STR_EQ(star.columns[0].name, "*");
    }

    // ---- 28. Mime predicates case-insensitive + parameters ----
    {
        NOVA_CHECK_TRUE(Mime::isImage("IMAGE/PNG"));
        NOVA_CHECK_TRUE(Mime::isText("TEXT/PLAIN"));
        NOVA_CHECK_TRUE(Mime::isText("text/plain; charset=utf-8"));
        NOVA_CHECK_TRUE(Mime::isAudio("Audio/Mpeg"));
        NOVA_CHECK_TRUE(Mime::isVideo("VIDEO/MP4"));
        NOVA_CHECK_TRUE(Mime::isArchive("Application/Zip"));
        NOVA_CHECK_TRUE(Mime::isArchive("application/zip; name=x"));
        NOVA_CHECK_FALSE(Mime::isImage("text/plain"));
    }

NOVA_TEST_END()
