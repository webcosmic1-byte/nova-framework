// ============================================================
//  nova::Version self-check
// ============================================================

#include <nova/Config.hpp>
#include <nova/Version.hpp>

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
    std::printf("nova::Version self-check\n");
    std::printf("========================\n\n");

    // ---- default / zero ----
    {
        const Version z;
        checkStr("default toString", z.toString(), "0.0.0");
        checkBool("default isZero", z.isZero(), true);
        checkBool("zero() isZero", Version::zero().isZero(), true);
        checkBool("1.0.0 not zero", Version(1, 0, 0).isZero(), false);
        checkStr("Version(1,2,3)", Version(1, 2, 3).toString(), "1.2.3");
        checkThrows("negative major", [] { Version v(-1, 0, 0); (void)v; });
    }

    // ---- parsing ----
    {
        const Version v("1.2.3-beta.1+build.5");
        checkInt("major", v.major(), 1);
        checkInt("minor", v.minor(), 2);
        checkInt("patch", v.patch(), 3);
        checkStr("toString", v.toString(), "1.2.3-beta.1+build.5");
        checkStr("toCoreString", v.toCoreString(), "1.2.3");
        checkStr("toStringWithoutBuild", v.toStringWithoutBuild(), "1.2.3-beta.1");
        checkStr("prereleaseString", v.prereleaseString(), "beta.1");
        checkStr("buildString", v.buildString(), "build.5");
        checkInt("prerelease count", static_cast<long long>(v.prerelease().size()), 2);
        checkStr("prerelease[0]", v.prerelease()[0], "beta");
        checkStr("prerelease[1]", v.prerelease()[1], "1");
        checkInt("build count", static_cast<long long>(v.build().size()), 2);
        checkStr("build[1]", v.build()[1], "5");
        checkBool("isPrerelease", v.isPrerelease(), true);
        checkBool("isStable", v.isStable(), false);
        checkBool("hasBuild", v.hasBuild(), true);
    }
    {
        const Version p("2.0.0");
        checkBool("plain isStable", p.isStable(), true);
        checkBool("plain isPrerelease", p.isPrerelease(), false);
        checkBool("plain hasBuild", p.hasBuild(), false);
        checkStr("plain prereleaseString empty", p.prereleaseString(), "");
        checkStr("plain buildString empty", p.buildString(), "");
        checkStr("plain toCoreString", p.toCoreString(), "2.0.0");
    }
    checkStr("parse build only", Version("1.0.0+001").toString(), "1.0.0+001");
    checkStr("parse pre only", Version("1.0.0-alpha").toString(), "1.0.0-alpha");
    checkStr("parse numeric pre", Version("1.0.0-0.3.7").toString(), "1.0.0-0.3.7");
    checkStr("parse hyphen in pre", Version("1.0.0-x-y-z.--").toString(), "1.0.0-x-y-z.--");
    checkStr("parse alpha numeric pre", Version("1.0.0-0a").toString(), "1.0.0-0a");
    checkStr("parse via fromString", Version::fromString("3.4.5").toString(), "3.4.5");
    checkStr("parse via parse", Version::parse("3.4.5-rc.1").toString(), "3.4.5-rc.1");

    // ---- invalid text ----
    checkBool("isValid 1.2.3", Version::isValid("1.2.3"), true);
    checkBool("isValid 1.2.3-beta.1+b", Version::isValid("1.2.3-beta.1+b"), true);
    checkBool("isValid 1.2", Version::isValid("1.2"), false);
    checkBool("isValid 1.2.3.4", Version::isValid("1.2.3.4"), false);
    checkBool("isValid 01.2.3", Version::isValid("01.2.3"), false);
    checkBool("isValid 1.02.3", Version::isValid("1.02.3"), false);
    checkBool("isValid 1.2.03", Version::isValid("1.2.03"), false);
    checkBool("isValid v1.2.3", Version::isValid("v1.2.3"), false);
    checkBool("isValid 1.2.3-", Version::isValid("1.2.3-"), false);
    checkBool("isValid 1.2.3+", Version::isValid("1.2.3+"), false);
    checkBool("isValid 1.2.3-01", Version::isValid("1.2.3-01"), false);
    checkBool("isValid 1.2.3-alpha..1", Version::isValid("1.2.3-alpha..1"), false);
    checkBool("isValid 1.2.3-alpha_1", Version::isValid("1.2.3-alpha_1"), false);
    checkBool("isValid 1.2.3- alpha", Version::isValid("1.2.3- alpha"), false);
    checkBool("isValid empty", Version::isValid(""), false);
    checkBool("isValid 1.2.x", Version::isValid("1.2.x"), false);
    checkBool("isValid 1.2.3+bad_char", Version::isValid("1.2.3+bad_char"), false);
    checkBool("isValid 9999999999.0.0", Version::isValid("9999999999.0.0"), false);
    checkThrows("ctor invalid", [] { Version v("not-a-version"); (void)v; });
    checkThrows("parse invalid", [] { (void)Version::parse("1.2"); });

    {
        Version out("9.9.9");
        checkBool("tryParse good", Version::tryParse("1.2.3-beta.1+build.5", out), true);
        checkStr("tryParse out", out.toString(), "1.2.3-beta.1+build.5");
        checkBool("tryParse bad", Version::tryParse("1.2", out), false);
        checkStr("tryParse bad keeps out", out.toString(), "1.2.3-beta.1+build.5");
    }

    // ---- semver 2.0.0 section 11 precedence chain ----
    {
        const char* chain[] = {
            "1.0.0-alpha", "1.0.0-alpha.1", "1.0.0-alpha.beta", "1.0.0-beta",
            "1.0.0-beta.2", "1.0.0-beta.11", "1.0.0-rc.1", "1.0.0"
        };
        const int count = static_cast<int>(sizeof(chain) / sizeof(chain[0]));
        bool ordered = true;
        for (int i = 0; i + 1 < count; ++i) {
            const Version a(chain[i]);
            const Version b(chain[i + 1]);
            if (!(a < b) || !(a.compare(b) == -1) || !(b > a) || (a == b)) ordered = false;
        }
        checkBool("spec chain ordered", ordered, true);
        checkInt("chain size", count, 8);
    }
    checkBool("major dominates", Version("2.0.0") > Version("1.9.9"), true);
    checkBool("minor dominates", Version("1.2.0") > Version("1.1.9"), true);
    checkBool("patch dominates", Version("1.1.2") > Version("1.1.1"), true);
    checkBool("pre < release", Version("1.0.0-alpha") < Version("1.0.0"), true);
    checkBool("numeric pre < alnum pre", Version("1.0.0-1") < Version("1.0.0-a"), true);
    checkBool("numeric pre compare", Version("1.0.0-2") < Version("1.0.0-11"), true);
    checkBool("build ignored ==", Version("1.0.0+a") == Version("1.0.0+b"), true);
    checkInt("build ignored compare", Version("1.0.0+a").compare(Version("1.0.0+b")), 0);
    checkBool("equalsExact build", Version("1.0.0+a").equalsExact(Version("1.0.0+b")), false);
    checkBool("equalsExact same", Version("1.0.0+a").equalsExact(Version("1.0.0+a")), true);
    checkBool("<= equal", Version("1.0.0") <= Version("1.0.0"), true);
    checkBool(">= equal", Version("1.0.0") >= Version("1.0.0"), true);
    checkBool("!= different", Version("1.0.0") != Version("1.0.1"), true);
    checkBool("sameMajor", Version("1.2.3").sameMajor(Version("1.9.0")), true);
    checkBool("sameMajor false", Version("1.2.3").sameMajor(Version("2.0.0")), false);
    checkBool("sameMinor", Version("1.2.3").sameMinor(Version("1.2.9")), true);
    checkBool("sameMinor false", Version("1.2.3").sameMinor(Version("1.3.0")), false);

    // ---- bump ----
    {
        const Version v("1.2.3-beta.1+build.5");
        checkStr("bumpMajor", v.bumpMajor().toString(), "2.0.0");
        checkStr("bumpMinor", v.bumpMinor().toString(), "1.3.0");
        checkStr("bumpPatch", v.bumpPatch().toString(), "1.2.4");
        checkStr("bumpMajor clears pre", Version("0.0.0").bumpMajor().toString(), "1.0.0");
        checkStr("bumpPatch from 0.9.9", Version("0.9.9").bumpPatch().toString(), "0.9.10");
    }

    // ---- prerelease / build edits ----
    {
        const Version v("1.2.3");
        checkStr("withPrerelease", v.withPrerelease("rc.1").toString(), "1.2.3-rc.1");
        checkStr("withPrerelease keeps build",
                 Version("1.2.3+b").withPrerelease("rc.1").toString(), "1.2.3-rc.1+b");
        checkStr("withoutPrerelease", Version("1.2.3-rc.1+b").withoutPrerelease().toString(), "1.2.3+b");
        checkStr("withBuild", v.withBuild("build.5").toString(), "1.2.3+build.5");
        checkStr("withoutBuild", Version("1.2.3-rc.1+b").withoutBuild().toString(), "1.2.3-rc.1");
        checkThrows("withPrerelease bad", [&v] { (void)v.withPrerelease("bad_1"); });
        checkThrows("withBuild bad", [&v] { (void)v.withBuild("bad_1"); });
        checkThrows("5-arg ctor bad pre",
                    [] { Version x(1, 2, 3, "bad_1", ""); (void)x; });
    }

    // ---- ranges ----
    checkBool("caret ^1.2.3 allows 1.9.0", Version("1.9.0").satisfiesCaret(Version("1.2.3")), true);
    checkBool("caret ^1.2.3 blocks 2.0.0", Version("2.0.0").satisfiesCaret(Version("1.2.3")), false);
    checkBool("caret ^1.2.3 blocks 1.2.2", Version("1.2.2").satisfiesCaret(Version("1.2.3")), false);
    checkBool("caret ^0.2.3 allows 0.2.9", Version("0.2.9").satisfiesCaret(Version("0.2.3")), true);
    checkBool("caret ^0.2.3 blocks 0.3.0", Version("0.3.0").satisfiesCaret(Version("0.2.3")), false);
    checkBool("caret ^0.0.3 allows 0.0.3", Version("0.0.3").satisfiesCaret(Version("0.0.3")), true);
    checkBool("caret ^0.0.3 blocks 0.0.4", Version("0.0.4").satisfiesCaret(Version("0.0.3")), false);
    checkBool("tilde ~1.2.3 allows 1.2.9", Version("1.2.9").satisfiesTilde(Version("1.2.3")), true);
    checkBool("tilde ~1.2.3 blocks 1.3.0", Version("1.3.0").satisfiesTilde(Version("1.2.3")), false);
    checkBool("tilde ~1.2.3 blocks 1.2.2", Version("1.2.2").satisfiesTilde(Version("1.2.3")), false);

    // ---- hash ----
    {
        const Version a("1.2.3-beta.1+x");
        const Version b("1.2.3-beta.1+y");
        const Version c("1.2.3");
        checkBool("hash equal (build ignored)", a.hash() == b.hash(), true);
        checkBool("hash differs", a.hash() != c.hash(), true);
        checkBool("std::hash equal", std::hash<Version>{}(a) == std::hash<Version>{}(b), true);

        std::unordered_set<Version> set;
        set.insert(a);
        set.insert(b);
        set.insert(c);
        checkInt("unordered_set dedupes", static_cast<long long>(set.size()), 2);
    }

    // ---- stream operators ----
    {
        const Version v("1.2.3-beta.1+build.5");
        std::ostringstream os;
        os << v;
        checkStr("operator<<", os.str(), "1.2.3-beta.1+build.5");

        std::istringstream is("1.2.3-beta.1+build.5");
        Version back;
        is >> back;
        checkBool("operator>> ok", static_cast<bool>(is), true);
        checkBool("operator>> value", back == v, true);

        std::istringstream bad("1.2");
        Version none("9.9.9");
        bad >> none;
        checkBool("operator>> bad sets failbit", bad.fail(), true);
        checkStr("operator>> bad leaves value", none.toString(), "9.9.9");
    }

    // ---- library version constants ----
    // Expected version hardcoded nahi: repo root ke .env se aata hai
    // (NOVA_VERSION=0.2.2). Bump karna ho to sirf .env badlo.
    {
        const Version lib = Version::library();

#ifndef NOVA_ENV_FILE
#define NOVA_ENV_FILE ".env"
#endif
        Config::loadEnv(NOVA_ENV_FILE);
        const std::string expectedText = Config::env("NOVA_VERSION", NOVA_VERSION_STRING);
        const Version expected(expectedText);

        checkStr("library() string", lib.toString(), expectedText);
        checkStr("libraryString()", Version::libraryString(), expectedText);
        checkStr("NOVA_VERSION_STRING", NOVA_VERSION_STRING, expectedText);
        checkInt("NOVA_VERSION_MAJOR", NOVA_VERSION_MAJOR, expected.major());
        checkInt("NOVA_VERSION_MINOR", NOVA_VERSION_MINOR, expected.minor());
        checkInt("NOVA_VERSION_PATCH", NOVA_VERSION_PATCH, expected.patch());
        checkBool("library() == parsed", lib == expected, true);
        checkBool("library() stable", lib.isStable(), true);
        checkBool("library() not zero", lib.isZero(), false);
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
