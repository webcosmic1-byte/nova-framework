// ============================================================
//  nova::Cookie self-check
// ============================================================

#include <nova/Http/Cookie.hpp>

#include <cstdio>
#include <ctime>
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
    std::printf("nova::Cookie self-check\n");
    std::printf("========================\n\n");

    // ---- basics ----
    {
        Cookie c("session", "abc123");
        checkStr("name", c.name(), "session");
        checkStr("value", c.value(), "abc123");
        checkStr("toPair", c.toPair(), "session=abc123");
        checkStr("default toString", c.toString(), "session=abc123");
        checkBool("isSession", c.isSession(), true);
        checkBool("isPersistent", c.isPersistent(), false);
        checkBool("isValid", c.isValid(), true);
        checkBool("isEmpty", c.isEmpty(), false);
        checkBool("default not expired", c.isExpired(), false);
        checkBool("no domain", c.hasDomain(), false);
        checkBool("no path by default", c.hasPath(), false);
        checkBool("no sameSite by default", c.hasSameSite(), false);
    }

    // ---- fluent setters ----
    {
        Cookie c = Cookie::create("sid", "x1");
        c.setPath("/").setHttpOnly(true).setSecure(true).setSameSite(SameSite::Lax)
            .setDomain("example.com").setMaxAge(3600);
        checkStr("full toString", c.toString(),
                 "sid=x1; Domain=example.com; Path=/; Max-Age=3600; Secure; HttpOnly; SameSite=Lax");
        checkBool("isPersistent", c.isPersistent(), true);
        checkBool("isSession false", c.isSession(), false);
        checkInt("maxAge", c.maxAge(), 3600);
        checkBool("hasMaxAge", c.hasMaxAge(), true);
        checkStr("path", c.path(), "/");
        checkBool("isSecure", c.isSecure(), true);
        checkBool("isHttpOnly", c.isHttpOnly(), true);
        checkStr("domain", c.domain(), "example.com");
    }

    // ---- expiry ----
    {
        Cookie c("a", "b");
        c.setExpires(0);
        checkStr("expires toString", c.toString(), "a=b; Expires=Thu, 01 Jan 1970 00:00:00 GMT");
        checkBool("expired in the past", c.isExpired(), true);
        checkBool("hasExpires", c.hasExpires(), true);
        checkInt("expires value", static_cast<long long>(c.expires()), 0);

        Cookie d("a", "b");
        d.setMaxAge(0);
        checkBool("Max-Age=0 expired", d.isExpired(), true);
        checkStr("expireNow", Cookie("x", "y").expireNow().toString(), "x=y; Max-Age=0");

        Cookie e = Cookie::expired("sid");
        checkStr("expired()", e.toString(), "sid=; Expires=Thu, 01 Jan 1970 00:00:00 GMT; Max-Age=0");

        Cookie future("f", "v");
        future.setExpires(static_cast<std::int64_t>(std::time(nullptr)) + 3600);
        checkBool("future not expired", future.isExpired(), false);
    }

    // ---- date helpers ----
    checkStr("formatDate epoch 0", Cookie::formatDate(0), "Thu, 01 Jan 1970 00:00:00 GMT");
    checkStr("formatDate 2026-12-25", Cookie::formatDate(1798156800), "Fri, 25 Dec 2026 00:00:00 GMT");
    checkInt("parseDate round-trip", static_cast<long long>(Cookie::parseDate("Thu, 01 Jan 1970 00:00:00 GMT")), 0);
    checkInt("parseDate 2026", static_cast<long long>(Cookie::parseDate("Fri, 25 Dec 2026 00:00:00 GMT")), 1798156800);
    checkInt("parseDate bad", static_cast<long long>(Cookie::parseDate("not a date")), 0);
    checkInt("parseDate no weekday",
             static_cast<long long>(Cookie::parseDate("25 Dec 2026 00:00:00 GMT")), 1798156800);

    // ---- SameSite helpers ----
    checkStr("sameSiteToString None", Cookie::sameSiteToString(SameSite::None), "None");
    checkStr("sameSiteToString Lax", Cookie::sameSiteToString(SameSite::Lax), "Lax");
    checkStr("sameSiteToString Strict", Cookie::sameSiteToString(SameSite::Strict), "Strict");
    checkBool("sameSiteFromString lax", Cookie::sameSiteFromString("lax") == SameSite::Lax, true);
    checkBool("sameSiteFromString Strict", Cookie::sameSiteFromString(" STRICT ") == SameSite::Strict, true);
    checkBool("sameSiteFromString None", Cookie::sameSiteFromString("none") == SameSite::None, true);
    checkBool("sameSiteFromString junk -> Lax", Cookie::sameSiteFromString("what") == SameSite::Lax, true);

    // ---- name validation ----
    checkBool("valid name", Cookie::isValidName("session_id"), true);
    checkBool("valid name dash", Cookie::isValidName("a-b.c"), true);
    checkBool("invalid name empty", Cookie::isValidName(""), false);
    checkBool("invalid name space", Cookie::isValidName("a b"), false);
    checkBool("invalid name semicolon", Cookie::isValidName("a;b"), false);
    checkBool("invalid value ;", Cookie("a", "x;y").isValid(), false);
    checkBool("invalid value newline", Cookie("a", "x\ny").isValid(), false);

    // ---- parse a Set-Cookie header ----
    {
        const Cookie c = Cookie::parse(
            "session=abc123; Path=/; Domain=example.com; Max-Age=3600; Secure; HttpOnly; SameSite=Strict");
        checkStr("parse name", c.name(), "session");
        checkStr("parse value", c.value(), "abc123");
        checkStr("parse path", c.path(), "/");
        checkStr("parse domain", c.domain(), "example.com");
        checkInt("parse maxAge", c.maxAge(), 3600);
        checkBool("parse secure", c.isSecure(), true);
        checkBool("parse httpOnly", c.isHttpOnly(), true);
        checkBool("parse sameSite", c.sameSite() == SameSite::Strict, true);
    }
    {
        const Cookie c = Cookie::parse("a=b; Expires=Fri, 25 Dec 2026 00:00:00 GMT");
        checkBool("parse expires", c.hasExpires(), true);
        checkInt("parse expires value", static_cast<long long>(c.expires()), 1798156800);
    }
    {
        const Cookie c = Cookie::parse("token=\"quoted value\"; HttpOnly");
        checkStr("parse quoted value", c.value(), "quoted value");
        checkBool("parse quoted httpOnly", c.isHttpOnly(), true);
    }
    checkBool("parse empty -> empty cookie", Cookie::parse("").isEmpty(), true);
    checkBool("parse junk no = -> name only", Cookie::parse("lonely").name() == "lonely", true);
    checkBool("parse bad max-age ignored", Cookie::parse("a=b; Max-Age=oops").hasMaxAge(), false);
    checkBool("parse case-insensitive attrs", Cookie::parse("a=b; httponly; SECURE").isHttpOnly(), true);

    // ---- parseAll (Cookie request header) ----
    {
        const auto cookies = Cookie::parseAll("a=1; b=2; c=3");
        checkInt("parseAll count", static_cast<long long>(cookies.size()), 3);
        checkStr("parseAll 0", cookies[0].name() + "=" + cookies[0].value(), "a=1");
        checkStr("parseAll 1", cookies[1].name() + "=" + cookies[1].value(), "b=2");
        checkStr("parseAll 2", cookies[2].name() + "=" + cookies[2].value(), "c=3");
        checkInt("parseAll empty", static_cast<long long>(Cookie::parseAll("").size()), 0);
        checkInt("parseAll junk skipped", static_cast<long long>(Cookie::parseAll(";;;").size()), 0);
    }

    // ---- comparison ----
    checkBool("== same", Cookie("a", "1") == Cookie("a", "1"), true);
    checkBool("!= different value", Cookie("a", "1") != Cookie("a", "2"), true);
    checkBool("!= different path", Cookie("a", "1").setPath("/") != Cookie("a", "1"), true);
    checkBool("== after same set", Cookie("a", "1").setPath("/") == Cookie("a", "1").setPath("/"), true);
    checkBool("clearPath", Cookie("a", "1").setPath("/").clearPath().hasPath(), false);
    checkBool("clearDomain", Cookie("a", "1").setDomain("x").clearDomain().hasDomain(), false);
    checkBool("clearMaxAge", Cookie("a", "1").setMaxAge(5).clearMaxAge().hasMaxAge(), false);
    checkBool("clearExpires", Cookie("a", "1").setExpires(5).clearExpires().hasExpires(), false);
    checkBool("clearSameSite", Cookie("a", "1").setSameSite(SameSite::Lax).clearSameSite().hasSameSite(), false);

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
