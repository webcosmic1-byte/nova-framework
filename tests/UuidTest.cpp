// ============================================================
//  nova::Uuid self-check
// ============================================================

#include <nova/Uuid.hpp>

#include <cstdio>
#include <sstream>
#include <string>
#include <unordered_set>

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
        std::printf("[PASS] %3d  %-30s threw\n", gNum, name);
    } else {
        ++gFail;
        std::printf("[FAIL] %3d  %-30s did not throw\n", gNum, name);
    }
}

} // namespace

int main()
{
    std::printf("nova::Uuid self-check\n");
    std::printf("=====================\n\n");

    // ---- nil / max ----
    {
        const Uuid n = Uuid::nil();
        checkStr("nil toString", n.toString(), "00000000-0000-0000-0000-000000000000");
        checkBool("nil isNil", n.isNil(), true);
        checkBool("nil isMax", n.isMax(), false);
        checkInt("nil version", n.version(), 0);
        checkInt("nil high", static_cast<long long>(n.high()), 0);
        checkInt("nil low", static_cast<long long>(n.low()), 0);

        const Uuid m = Uuid::max();
        checkStr("max toString", m.toString(), "ffffffff-ffff-ffff-ffff-ffffffffffff");
        checkBool("max isMax", m.isMax(), true);
        checkBool("max isNil", m.isNil(), false);
        checkInt("max version", m.version(), 15);
        checkInt("max variant", m.variant(), 3);
    }

    // ---- well-known namespaces ----
    checkStr("dns namespace", Uuid::dns().toString(), "6ba7b810-9dad-11d1-80b4-00c04fd430c8");
    checkStr("url namespace", Uuid::url().toString(), "6ba7b811-9dad-11d1-80b4-00c04fd430c8");
    checkStr("oid namespace", Uuid::oid().toString(), "6ba7b812-9dad-11d1-80b4-00c04fd430c8");
    checkStr("x500 namespace", Uuid::x500().toString(), "6ba7b814-9dad-11d1-80b4-00c04fd430c8");
    checkInt("dns version", Uuid::dns().version(), 1);
    checkInt("dns variant", Uuid::dns().variant(), 1);

    // ---- v3 (MD5) test vectors, cross-checked with Python uuid.uuid3 ----
    checkStr("v3 dns www.example.com", Uuid::v3(Uuid::dns(), "www.example.com").toString(),
             "5df41881-3aed-3515-88a7-2f4a814cf09e");
    checkStr("v3 url www.example.com", Uuid::v3(Uuid::url(), "www.example.com").toString(),
             "a777199a-c522-31c4-8f4b-335feec7215b");
    checkStr("v3 dns empty name", Uuid::v3(Uuid::dns(), "").toString(),
             "c87ee674-4ddc-3efe-a74e-dfe25da5d7b3");
    checkStr("v3 dns hello", Uuid::v3(Uuid::dns(), "hello").toString(),
             "0bacede4-4014-3f9d-b720-173f68a1c933");
    checkStr("v3 oid www.example.com", Uuid::v3(Uuid::oid(), "www.example.com").toString(),
             "c2c1e4de-6589-389e-9375-32a90c6a83a8");
    checkStr("v3 x500 www.example.com", Uuid::v3(Uuid::x500(), "www.example.com").toString(),
             "f4ea5e25-91d4-38b0-b74f-af6c57210cae");
    checkStr("v3 custom ns test",
             Uuid::v3(Uuid("1b4e28ba-2fa1-11d2-883f-0016d3cca427"), "test").toString(),
             "0a3b928e-f10b-36ba-8c07-7a7597c68861");
    checkStr("v3 dns 1000 x 'a'", Uuid::v3(Uuid::dns(), std::string(1000, 'a')).toString(),
             "725a217e-8bab-3652-9725-d0ab6260e34b");
    checkStr("v3 string namespace overload",
             Uuid::v3("6ba7b810-9dad-11d1-80b4-00c04fd430c8", "www.example.com").toString(),
             "5df41881-3aed-3515-88a7-2f4a814cf09e");
    checkInt("v3 version", Uuid::v3(Uuid::dns(), "www.example.com").version(), 3);
    checkInt("v3 variant", Uuid::v3(Uuid::dns(), "www.example.com").variant(), 1);
    checkBool("v3 isV3", Uuid::v3(Uuid::dns(), "www.example.com").isV3(), true);
    checkBool("v3 isRFC4122", Uuid::v3(Uuid::dns(), "www.example.com").isRFC4122(), true);

    // ---- v5 (SHA-1) test vectors, cross-checked with Python uuid.uuid5 ----
    checkStr("v5 dns www.example.com", Uuid::v5(Uuid::dns(), "www.example.com").toString(),
             "2ed6657d-e927-568b-95e1-2665a8aea6a2");
    checkStr("v5 url www.example.com", Uuid::v5(Uuid::url(), "www.example.com").toString(),
             "b63cdfa4-3df9-568e-97ae-006c5b8fd652");
    checkStr("v5 dns empty name", Uuid::v5(Uuid::dns(), "").toString(),
             "4ebd0208-8328-5d69-8c44-ec50939c0967");
    checkStr("v5 dns hello", Uuid::v5(Uuid::dns(), "hello").toString(),
             "9342d47a-1bab-5709-9869-c840b2eac501");
    checkStr("v5 oid www.example.com", Uuid::v5(Uuid::oid(), "www.example.com").toString(),
             "a5e87d3b-479e-52da-b98a-db251a851854");
    checkStr("v5 x500 www.example.com", Uuid::v5(Uuid::x500(), "www.example.com").toString(),
             "a1d3adb1-15b7-5395-a05f-9051a08769a2");
    checkStr("v5 custom ns test",
             Uuid::v5(Uuid("1b4e28ba-2fa1-11d2-883f-0016d3cca427"), "test").toString(),
             "9e1ca47e-1367-549a-80dc-e301097bed7e");
    checkStr("v5 dns 1000 x 'a'", Uuid::v5(Uuid::dns(), std::string(1000, 'a')).toString(),
             "062a6b1a-ddc3-5fcc-b238-790846e533d6");
    checkStr("v5 string namespace overload",
             Uuid::v5("6ba7b810-9dad-11d1-80b4-00c04fd430c8", "www.example.com").toString(),
             "2ed6657d-e927-568b-95e1-2665a8aea6a2");
    checkInt("v5 version", Uuid::v5(Uuid::dns(), "www.example.com").version(), 5);
    checkInt("v5 variant", Uuid::v5(Uuid::dns(), "www.example.com").variant(), 1);
    checkBool("v5 isV5", Uuid::v5(Uuid::dns(), "www.example.com").isV5(), true);
    checkBool("v5 != v3", Uuid::v5(Uuid::dns(), "x") != Uuid::v3(Uuid::dns(), "x"), true);
    checkBool("v5 same name same id",
              Uuid::v5(Uuid::dns(), "abc") == Uuid::v5(Uuid::dns(), "abc"), true);

    // ---- v4 (random) ----
    {
        const Uuid a = Uuid::v4();
        checkInt("v4 version", a.version(), 4);
        checkInt("v4 variant", a.variant(), 1);
        checkBool("v4 isV4", a.isV4(), true);
        checkBool("v4 not nil", a.isNil(), false);
        checkBool("random() == v4 shape", Uuid::random().isV4(), true);

        std::unordered_set<Uuid> seen;
        int badVersion = 0;
        for (int i = 0; i < 500; ++i) {
            const Uuid u = Uuid::v4();
            if (u.version() != 4 || u.variant() != 1) ++badVersion;
            seen.insert(u);
        }
        checkInt("v4 500 all version 4", badVersion, 0);
        checkInt("v4 500 unique", static_cast<long long>(seen.size()), 500);
    }

    // ---- parsing ----
    {
        const std::string text = "6ba7b810-9dad-11d1-80b4-00c04fd430c8";
        checkStr("parse lowercase", Uuid(text).toString(), text);
        checkStr("parse uppercase", Uuid("6BA7B810-9DAD-11D1-80B4-00C04FD430C8").toString(), text);
        checkStr("parse mixed case", Uuid("6ba7B810-9Dad-11d1-80b4-00C04fd430C8").toString(), text);
        checkStr("parse braced", Uuid("{" + text + "}").toString(), text);
        checkStr("parse urn", Uuid("urn:uuid:" + text).toString(), text);
        checkStr("parse URN upper", Uuid("URN:UUID:" + text).toString(), text);
        checkStr("parse compact", Uuid("6ba7b8109dad11d180b400c04fd430c8").toString(), text);
        checkStr("parse padded spaces", Uuid("  " + text + "  ").toString(), text);
        checkStr("fromString", Uuid::fromString(text).toString(), text);
    }
    checkBool("isValid good", Uuid::isValid("6ba7b810-9dad-11d1-80b4-00c04fd430c8"), true);
    checkBool("isValid compact", Uuid::isValid("6ba7b8109dad11d180b400c04fd430c8"), true);
    checkBool("isValid short", Uuid::isValid("6ba7b810-9dad-11d1-80b4-00c04fd430c"), false);
    checkBool("isValid bad char", Uuid::isValid("6ba7b810-9dad-11d1-80b4-00c04fd430cz"), false);
    checkBool("isValid bad hyphen pos", Uuid::isValid("6ba7b81-09dad-11d1-80b4-00c04fd430c8"), false);
    checkBool("isValid empty", Uuid::isValid(""), false);
    checkBool("isValid braces only", Uuid::isValid("{}"), false);
    checkBool("isValid 33 chars", Uuid::isValid("6ba7b810-9dad-11d1-80b4-00c04fd430c8a"), false);

    {
        Uuid out;
        checkBool("tryParse good", Uuid::tryParse("6ba7b810-9dad-11d1-80b4-00c04fd430c8", out), true);
        checkStr("tryParse out", out.toString(), "6ba7b810-9dad-11d1-80b4-00c04fd430c8");
        checkBool("tryParse bad", Uuid::tryParse("not-a-uuid", out), false);
        checkStr("tryParse bad keeps out", out.toString(), "6ba7b810-9dad-11d1-80b4-00c04fd430c8");
    }

    checkThrows("ctor invalid text", [] { Uuid u("not-a-uuid"); (void)u; });
    checkThrows("fromString invalid", [] { (void)Uuid::fromString("zzzz"); });
    checkThrows("v3 bad namespace", [] { (void)Uuid::v3(std::string("bad"), "name"); });
    checkThrows("v5 bad namespace", [] { (void)Uuid::v5(std::string("bad"), "name"); });

    // ---- bytes ----
    {
        const Uuid u("6ba7b810-9dad-11d1-80b4-00c04fd430c8");
        checkInt("byte(0)", u.byte(0), 0x6b);
        checkInt("byte(1)", u.byte(1), 0xa7);
        checkInt("byte(15)", u.byte(15), 0xc8);
        checkThrows("byte(16)", [&u] { (void)u.byte(16); });

        const auto bytes = u.toBytes();
        checkInt("toBytes size", static_cast<long long>(bytes.size()), 16);
        checkBool("toBytes round-trip", Uuid(bytes) == u, true);
        checkBool("pointer ctor", Uuid(bytes.data(), 16) == u, true);
        checkThrows("pointer ctor short", [&bytes] { (void)Uuid(bytes.data(), 15); });
        checkThrows("pointer ctor null", [] { (void)Uuid(static_cast<const std::uint8_t*>(nullptr), 16); });

        checkInt("high()", static_cast<long long>(u.high()),
                 static_cast<long long>(0x6ba7b8109dad11d1ull));
        checkInt("low()", static_cast<long long>(u.low()),
                 static_cast<long long>(0x80b400c04fd430c8ull));
    }

    // ---- text forms ----
    {
        const Uuid u("6ba7b810-9dad-11d1-80b4-00c04fd430c8");
        checkStr("toUpperString", u.toUpperString(), "6BA7B810-9DAD-11D1-80B4-00C04FD430C8");
        checkStr("toCompactString", u.toCompactString(), "6ba7b8109dad11d180b400c04fd430c8");
        checkStr("toBracedString", u.toBracedString(), "{6ba7b810-9dad-11d1-80b4-00c04fd430c8}");
        checkStr("toUrn", u.toUrn(), "urn:uuid:6ba7b810-9dad-11d1-80b4-00c04fd430c8");
        checkInt("toString length", static_cast<long long>(u.toString().size()), 36);
    }

    // ---- comparison ----
    {
        const Uuid a("00000000-0000-0000-0000-000000000001");
        const Uuid b("00000000-0000-0000-0000-000000000002");
        const Uuid c = a;
        checkBool("== same", a == c, true);
        checkBool("!= different", a != b, true);
        checkBool("< ", a < b, true);
        checkBool("<= same", a <= c, true);
        checkBool("> ", b > a, true);
        checkBool(">= same", a >= c, true);
        checkBool("nil < one", Uuid::nil() < a, true);
        checkBool("max > one", Uuid::max() > b, true);
    }

    // ---- hash ----
    {
        const Uuid a("6ba7b810-9dad-11d1-80b4-00c04fd430c8");
        const Uuid b("6ba7b810-9dad-11d1-80b4-00c04fd430c8");
        const Uuid c("6ba7b811-9dad-11d1-80b4-00c04fd430c8");
        checkBool("hash equal", a.hash() == b.hash(), true);
        checkBool("hash differs", a.hash() != c.hash(), true);
        checkBool("std::hash equal", std::hash<Uuid>{}(a) == std::hash<Uuid>{}(b), true);

        std::unordered_set<Uuid> set;
        set.insert(a);
        set.insert(c);
        set.insert(b);
        checkInt("unordered_set dedupes", static_cast<long long>(set.size()), 2);
    }

    // ---- stream operators ----
    {
        const Uuid u("2ed6657d-e927-568b-95e1-2665a8aea6a2");
        std::ostringstream os;
        os << u;
        checkStr("operator<<", os.str(), "2ed6657d-e927-568b-95e1-2665a8aea6a2");

        std::istringstream is("2ed6657d-e927-568b-95e1-2665a8aea6a2");
        Uuid back;
        is >> back;
        checkBool("operator>> ok", static_cast<bool>(is), true);
        checkBool("operator>> value", back == u, true);

        std::istringstream bad("not-a-uuid");
        Uuid none;
        bad >> none;
        checkBool("operator>> bad sets failbit", bad.fail(), true);
        checkBool("operator>> bad leaves nil", none.isNil(), true);
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
