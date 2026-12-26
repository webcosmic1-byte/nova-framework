// ============================================================
//  nova::Regex self-check
// ============================================================

#include <nova/Regex.hpp>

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
    std::printf("nova::Regex self-check\n");
    std::printf("=======================\n\n");

    // ---- compile / validity ----
    {
        const Regex re("\\d+");
        checkBool("ok", re.ok(), true);
        checkStr("pattern", re.pattern(), "\\d+");
        checkStr("error empty", re.error(), "");
        checkBool("isIgnoreCase false", re.isIgnoreCase(), false);
        checkBool("isValid good", Regex::isValid("\\d+"), true);
        checkBool("isValid bad", Regex::isValid("("), false);
        const Regex bad("(");
        checkBool("bad ok false", bad.ok(), false);
        checkBool("bad error not empty", !bad.error().empty(), true);
        checkBool("bad matches false", bad.matches("x"), false);
        checkBool("bad contains false", bad.contains("x"), false);
        checkBool("bad find unmatched", bad.find("x").matched, false);
        checkBool("bad replace returns text", bad.replace("x", "y") == "x", true);
        checkBool("compile static", Regex::compile("[a-z]+").ok(), true);
        checkBool("default ctor not ok", Regex().ok(), false);
        checkBool("default matches false", Regex().matches("x"), false);
        checkBool("ignoreCase flag", Regex("abc", true).isIgnoreCase(), true);
        checkBool("ignoreCase matches", Regex("abc", true).matches("ABC"), true);
        checkBool("case-sensitive no match", Regex("abc").matches("ABC"), false);
    }

    // ---- matches / contains ----
    {
        const Regex re("\\d{4}-\\d{2}-\\d{2}");
        checkBool("matches date", re.matches("2026-12-25"), true);
        checkBool("matches partial false", re.matches("on 2026-12-25"), false);
        checkBool("contains date", re.contains("on 2026-12-25!"), true);
        checkBool("contains false", re.contains("no date"), false);
        checkBool("search alias", re.search("2026-12-25"), true);
        checkBool("test one-shot", Regex::test("\\d+", "abc123"), true);
        checkBool("test one-shot false", Regex::test("\\d+", "abc"), false);
    }

    // ---- find + groups ----
    {
        const Regex re("(\\d{4})-(\\d{2})-(\\d{2})");
        const RegexMatch m = re.find("date: 2026-12-25 end");
        checkBool("find matched", m.matched, true);
        checkInt("find position", static_cast<long long>(m.position), 6);
        checkInt("find length", static_cast<long long>(m.length), 10);
        checkInt("find groups size", static_cast<long long>(m.size()), 4);
        checkStr("group 0", m.group(0), "2026-12-25");
        checkStr("group 1 (year)", m.group(1), "2026");
        checkStr("group 2 (month)", m.group(2), "12");
        checkStr("group 3 (day)", m.group(3), "25");
        checkStr("group out of range", m.group(9), "");
        checkBool("hasGroup 3", m.hasGroup(3), true);
        checkBool("hasGroup 9", m.hasGroup(9), false);
        checkStr("operator[]", m[2], "12");
        checkStr("text()", m.text(), "2026-12-25");
        checkBool("empty false", m.empty(), false);

        const RegexMatch none = re.find("no date here");
        checkBool("find none matched false", none.matched, false);
        checkBool("find none empty", none.empty(), true);
        checkInt("find none size", static_cast<long long>(none.size()), 0);

        const RegexMatch full = re.match("2026-12-25");
        checkBool("match full", full.matched, true);
        checkStr("match group 1", full.group(1), "2026");
        checkBool("match partial false", re.match("on 2026-12-25").matched, false);

        checkStr("groups()", re.groups("2026-12-25")[1], "2026");
        checkStr("group(text, i)", re.group("2026-12-25", 3), "25");
        checkInt("groups() empty when no match", static_cast<long long>(re.groups("x").size()), 0);
        checkStr("firstMatch one-shot", Regex::firstMatch("(\\w+)@(\\w+)", "me@nova").group(2), "nova");
    }

    // ---- findAll ----
    {
        const Regex re("(\\d+)-(\\d+)");
        const auto all = re.findAll("1-2 and 30-40 and 500-600");
        checkInt("findAll count", static_cast<long long>(all.size()), 3);
        checkStr("findAll[0] group 1", all[0].group(1), "1");
        checkStr("findAll[1] full", all[1].text(), "30-40");
        checkStr("findAll[2] group 2", all[2].group(2), "600");
        checkInt("findAll[1] position", static_cast<long long>(all[1].position), 8);

        const auto texts = re.findAllText("a1-2b3-4c");
        checkInt("findAllText count", static_cast<long long>(texts.size()), 2);
        checkStr("findAllText[1]", texts[1], "3-4");
        checkInt("count", static_cast<long long>(re.count("1-2 3-4 5-6")), 3);
        checkInt("count zero", static_cast<long long>(re.count("nothing")), 0);
    }

    // ---- replace / split ----
    {
        const Regex re("(\\d{4})-(\\d{2})-(\\d{2})");
        checkStr("replace with groups", re.replace("2026-12-25", "$3/$2/$1"), "25/12/2026");
        checkStr("replace all", Regex("o").replace("foo boo", "0"), "f00 b00");
        checkStr("replaceFirst", Regex("o").replaceFirst("foo boo", "0"), "f0o boo");
        checkStr("replace none", Regex("z").replace("abc", "x"), "abc");

        const auto parts = Regex("\\s+").split("a  b   c");
        checkInt("split count", static_cast<long long>(parts.size()), 3);
        checkStr("split[0]", parts[0], "a");
        checkStr("split[2]", parts[2], "c");
        const auto csv = Regex(",").split("a,b,c");
        checkInt("split csv", static_cast<long long>(csv.size()), 3);
        checkStr("split csv[1]", csv[1], "b");
    }

    // ---- escape ----
    checkStr("escape dots", Regex::escape("a.b"), "a\\.b");
    checkStr("escape brackets", Regex::escape("(x)"), "\\(x\\)");
    checkStr("escape plain", Regex::escape("abc123"), "abc123");
    checkBool("escaped text matches literally", Regex(Regex::escape("a.b*c")).matches("a.b*c"), true);
    checkBool("escaped text no regex meaning", Regex(Regex::escape("a.b")).matches("axb"), false);

    // ---- useful patterns ----
    checkBool("email pattern", Regex("[\\w.]+@[\\w.]+\\.[a-z]{2,}").matches("me@example.com"), true);
    checkBool("email pattern rejects", Regex("[\\w.]+@[\\w.]+\\.[a-z]{2,}").matches("not-an-email"), false);
    checkBool("ipv4-ish", Regex("\\d{1,3}(\\.\\d{1,3}){3}").matches("192.168.0.1"), true);

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
