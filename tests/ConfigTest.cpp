// ============================================================
//  nova::Config self-check
// ============================================================

#include <nova/Config.hpp>

#include <cstdio>
#include <string>

#include <nova/File/FileSystem.hpp>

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
    std::printf("nova::Config self-check\n");
    std::printf("=======================\n\n");

    // ---- fromText / dot notation ----
    {
        const Config cfg = Config::fromText(R"({
            "app": {"name": "Nova", "port": 8080, "debug": true, "ratio": 1.5, "tags": ["a", "b"]},
            "db": {"host": "localhost"}
        })");
        checkBool("has app.name", cfg.has("app.name"), true);
        checkBool("has missing", cfg.has("app.nope"), false);
        checkBool("has section", cfg.has("app"), true);
        checkStr("getString", cfg.getString("app.name"), "Nova");
        checkInt("getInt", cfg.getInt("app.port"), 8080);
        checkBool("getBool", cfg.getBool("app.debug"), true);
        checkBool("getDouble", cfg.getDouble("app.ratio") == 1.5, true);
        checkStr("get missing default", cfg.getString("app.nope", "d"), "d");
        checkInt("getInt missing default", cfg.getInt("app.nope", 7), 7);
        checkInt("getArray size", static_cast<long long>(cfg.getArray("app.tags").size()), 2);
        checkInt("getArray on non-array", static_cast<long long>(cfg.getArray("app.name").size()), 0);
        checkStr("section", cfg.section("db")["host"].asString(), "localhost");
        checkBool("section missing empty", cfg.section("nope").isObject(), true);
        checkInt("keys size", static_cast<long long>(cfg.keys().size()), 2);
        checkInt("size", static_cast<long long>(cfg.size()), 2);
        checkBool("isEmpty false", cfg.isEmpty(), false);
        checkStr("get nested object", cfg.get("db")["host"].asString(), "localhost");
    }

    // ---- set / remove / merge ----
    {
        Config cfg;
        checkBool("empty isEmpty", cfg.isEmpty(), true);
        checkBool("set nested", cfg.set("app.name", "Nova"), true);
        checkBool("set deep", cfg.set("a.b.c", 5), true);
        checkInt("get deep", cfg.getInt("a.b.c"), 5);
        checkBool("has deep", cfg.has("a.b.c"), true);
        cfg.set("app.port", 8080);
        checkInt("set second key", cfg.getInt("app.port"), 8080);
        checkInt("keys after set", static_cast<long long>(cfg.keys().size()), 2);
        checkBool("remove deep", cfg.remove("a.b.c"), true);
        checkBool("removed gone", cfg.has("a.b.c"), false);
        checkBool("remove missing", cfg.remove("nope.nope"), false);
        Config other;
        other.set("app.debug", true);
        cfg.merge(other);
        checkBool("merge", cfg.getBool("app.debug"), true);
        checkStr("merge kept old", cfg.getString("app.name"), "Nova");
        checkBool("all is object", cfg.all().isObject(), true);
        cfg.clear();
        checkBool("clear", cfg.isEmpty(), true);
    }

    // ---- load / save file ----
    {
        const std::string dir = "nova_config_test_dir";
        FileSystem::removeAll(dir);
        FileSystem::createDirectories(dir);
        FileSystem::writeAll(dir + "/app.json", R"({"name": "Nova", "port": 8080})");
        FileSystem::writeAll(dir + "/db.json", R"({"host": "localhost", "user": "root"})");
        FileSystem::writeAll(dir + "/notes.txt", "ignore me");

        Config cfg;
        checkBool("loadDirectory", cfg.loadDirectory(dir), true);
        checkStr("section app name", cfg.getString("app.name"), "Nova");
        checkInt("section app port", cfg.getInt("app.port"), 8080);
        checkStr("section db host", cfg.getString("db.host"), "localhost");
        checkBool("txt ignored", cfg.has("notes"), false);

        Config single;
        checkBool("loadFile with section", single.loadFile(dir + "/app.json", "app"), true);
        checkStr("loadFile section value", single.getString("app.name"), "Nova");
        Config plain;
        checkBool("loadFile no section", plain.loadFile(dir + "/app.json"), true);
        checkStr("loadFile flat value", plain.getString("name"), "Nova");
        checkBool("loadFile missing", plain.loadFile(dir + "/nope.json"), false);
        checkBool("loadText bad json", plain.loadText("{oops"), false);
        checkBool("loadText non object", plain.loadText("[1,2]"), false);
        checkBool("loadDirectory missing", cfg.loadDirectory(dir + "_nope"), false);

        checkBool("save", cfg.save(dir + "/saved.json"), true);
        const Config reloaded = Config::fromFile(dir + "/saved.json");
        checkStr("saved round-trip", reloaded.getString("app.name"), "Nova");
        checkInt("saved round-trip port", reloaded.getInt("app.port"), 8080);

        FileSystem::removeAll(dir);
    }

    // ---- .env ----
    {
        const auto env = Config::parseEnv(
            "# comment\n"
            "APP_NAME=Nova\n"
            "APP_PORT=8080\n"
            "QUOTED=\"hello world\"\n"
            "SINGLE='x y'\n"
            "export EXPORTED=yes\n"
            "INLINE=value # trailing\n"
            "EMPTY=\n"
            "  SPACED =  trimmed  \n"
            "NOEQUALS\n");
        checkStr("parseEnv APP_NAME", env.at("APP_NAME"), "Nova");
        checkStr("parseEnv APP_PORT", env.at("APP_PORT"), "8080");
        checkStr("parseEnv quoted", env.at("QUOTED"), "hello world");
        checkStr("parseEnv single", env.at("SINGLE"), "x y");
        checkStr("parseEnv exported", env.at("EXPORTED"), "yes");
        checkStr("parseEnv inline comment", env.at("INLINE"), "value");
        checkStr("parseEnv empty", env.at("EMPTY"), "");
        checkStr("parseEnv spaced", env.at("SPACED"), "trimmed");
        checkBool("parseEnv comment skipped", env.count("# comment") == 0, true);
        checkBool("parseEnv no equals skipped", env.count("NOEQUALS") == 0, true);

        const std::string dir = "nova_config_env_dir";
        FileSystem::removeAll(dir);
        FileSystem::createDirectories(dir);
        FileSystem::writeAll(dir + "/.env", "NOVA_TEST_KEY=from_file\nNOVA_TEST_NUM=42\nNOVA_TEST_BOOL=true\n");
        checkBool("loadEnv", Config::loadEnv(dir + "/.env"), true);
        checkStr("env after loadEnv", Config::env("NOVA_TEST_KEY"), "from_file");
        checkInt("envInt", Config::envInt("NOVA_TEST_NUM"), 42);
        checkBool("envBool", Config::envBool("NOVA_TEST_BOOL", false), true);
        checkBool("hasEnv", Config::hasEnv("NOVA_TEST_KEY"), true);
        checkBool("hasEnv missing", Config::hasEnv("NOVA_TEST_NOPE"), false);
        checkStr("env missing default", Config::env("NOVA_TEST_NOPE", "d"), "d");
        checkInt("envInt missing default", Config::envInt("NOVA_TEST_NOPE", -1), -1);
        checkBool("envBool missing default", Config::envBool("NOVA_TEST_NOPE", true), true);

        Config::setEnv("NOVA_TEST_SET", "abc");
        checkStr("setEnv", Config::env("NOVA_TEST_SET"), "abc");
        Config::setEnv("NOVA_TEST_SET", "xyz");
        checkStr("setEnv overwrite", Config::env("NOVA_TEST_SET"), "xyz");
        Config::unsetEnv("NOVA_TEST_SET");
        checkBool("unsetEnv", Config::hasEnv("NOVA_TEST_SET"), false);
        checkBool("loadEnv missing", Config::loadEnv(dir + "/nope.env"), false);

        FileSystem::removeAll(dir);
    }

    std::printf("\n====================\n");
    std::printf("Total: %d checks | PASS: %d | FAIL: %d\n", gPass + gFail, gPass, gFail);
    std::printf("%s\n", gFail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return gFail == 0 ? 0 : 1;
}
