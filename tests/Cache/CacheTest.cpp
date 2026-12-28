// ============================================================
//  nova::Cache self-check (memory + file driver, TTL, tags)
// ============================================================

#include <nova/Test.hpp>
#include <nova/Cache.hpp>
#include <nova/Thread.hpp>
#include <nova/File/FileSystem.hpp>
#include <nova/File/TempFile.hpp>

#include <string>
#include <vector>

using namespace nova;

NOVA_TEST_MAIN("nova::Cache")

    // ---- memory: put / get / has ----
    {
        Cache cache;
        NOVA_CHECK_STR_EQ(cache.driverName(), "memory");
        NOVA_CHECK_FALSE(cache.has("name"));

        cache.put("name", Json("Nova"), 60);
        NOVA_CHECK_TRUE(cache.has("name"));
        NOVA_CHECK_STR_EQ(cache.get("name").asString(), "Nova");
        NOVA_CHECK_STR_EQ(cache.getString("name"), "Nova");
        NOVA_CHECK_STR_EQ(cache.getString("nope", "def"), "def");
    }

    // ---- number + object ----
    {
        Cache cache;
        cache.put("n", Json(7), 60);
        NOVA_CHECK_EQ(cache.getInt("n"), 7);
        NOVA_CHECK_EQ(cache.getInt("missing", -1), -1);

        Json obj = Json::object();
        obj["a"] = Json(1);
        cache.put("obj", obj, 60);
        NOVA_CHECK_EQ(cache.get("obj")["a"].toInt(), 1);
    }

    // ---- forget / pull ----
    {
        Cache cache;
        cache.put("k", Json("v"), 60);
        NOVA_CHECK_TRUE(cache.forget("k"));
        NOVA_CHECK_FALSE(cache.forget("k"));
        NOVA_CHECK_FALSE(cache.has("k"));

        cache.put("p", Json("x"), 60);
        NOVA_CHECK_STR_EQ(cache.pull("p").asString(), "x");
        NOVA_CHECK_FALSE(cache.has("p"));
        NOVA_CHECK_STR_EQ(cache.pull("nope", Json("d")).asString(), "d");
    }

    // ---- add: sirf pehli baar ----
    {
        Cache cache;
        NOVA_CHECK_TRUE(cache.add("once", Json(1), 60));
        NOVA_CHECK_FALSE(cache.add("once", Json(2), 60));
        NOVA_CHECK_EQ(cache.getInt("once"), 1);
    }

    // ---- TTL: expire hone par miss ----
    {
        Cache cache;
        cache.put("short", Json("v"), 1);
        NOVA_CHECK_TRUE(cache.has("short"));
        Thread::sleepMillis(1100);
        NOVA_CHECK_FALSE(cache.has("short"));
        NOVA_CHECK_STR_EQ(cache.get("short", Json("gone")).asString(), "gone");
    }

    // ---- remember: miss par fn, phir cache ----
    {
        Cache cache;
        int calls = 0;
        auto fn = [&calls] {
            ++calls;
            return Json(6 * 7);
        };
        NOVA_CHECK_EQ(cache.remember("answer", 60, fn).toInt(), 42);
        NOVA_CHECK_EQ(cache.remember("answer", 60, fn).toInt(), 42);
        NOVA_CHECK_EQ(calls, 1);
    }

    // ---- increment / decrement ----
    {
        Cache cache;
        NOVA_CHECK_EQ(cache.increment("hits"), 1);
        NOVA_CHECK_EQ(cache.increment("hits"), 2);
        NOVA_CHECK_EQ(cache.increment("hits", 5), 7);
        NOVA_CHECK_EQ(cache.decrement("hits"), 6);
        NOVA_CHECK_EQ(cache.getInt("hits"), 6);
    }

    // ---- flush ----
    {
        Cache cache;
        cache.put("a", Json(1), 60);
        cache.put("b", Json(2), 60);
        NOVA_CHECK_EQ(static_cast<int>(cache.count()), 2);
        cache.flush();
        NOVA_CHECK_EQ(static_cast<int>(cache.count()), 0);
        NOVA_CHECK_FALSE(cache.has("a"));
    }

    // ---- keys ----
    {
        Cache cache;
        cache.put("one", Json(1), 60);
        cache.put("two", Json(2), 60);
        std::vector<std::string> keys = cache.keys();
        NOVA_CHECK_EQ(static_cast<int>(keys.size()), 2);
    }

    // ---- tags ----
    {
        Cache cache;
        cache.put("user:1", Json(1), 60, {"users"});
        cache.put("user:2", Json(2), 60, {"users"});
        cache.put("post:1", Json(3), 60, {"posts"});

        cache.flushTag("users");
        NOVA_CHECK_FALSE(cache.has("user:1"));
        NOVA_CHECK_FALSE(cache.has("user:2"));
        NOVA_CHECK_TRUE(cache.has("post:1"));

        cache.flushTag("posts");
        NOVA_CHECK_FALSE(cache.has("post:1"));
    }

    // ---- file driver ----
    {
        const std::string dir = TempFile::uniquePath("nova-cache");
        Cache disk = Cache::file(dir);
        NOVA_CHECK_STR_EQ(disk.driverName(), "file");

        disk.put("name", Json("disk"), 60);
        NOVA_CHECK_TRUE(disk.has("name"));
        NOVA_CHECK_STR_EQ(disk.getString("name"), "disk");
        NOVA_CHECK_EQ(static_cast<int>(disk.count()), 1);

        // key me slash ho to bhi safe
        disk.put("a/b/c", Json(1), 60);
        NOVA_CHECK_EQ(disk.getInt("a/b/c"), 1);

        // doosra Cache object usi folder se value padh le
        Cache disk2 = Cache::file(dir);
        NOVA_CHECK_STR_EQ(disk2.getString("name"), "disk");

        disk.flush();
        NOVA_CHECK_FALSE(disk.has("name"));
        NOVA_CHECK_EQ(static_cast<int>(disk.count()), 0);

        FileSystem::removeAll(dir);
    }

    // ---- file driver: TTL + tags ----
    {
        const std::string dir = TempFile::uniquePath("nova-cache-ttl");
        Cache disk = Cache::file(dir);

        disk.put("short", Json("v"), 1);
        NOVA_CHECK_TRUE(disk.has("short"));
        Thread::sleepMillis(1100);
        NOVA_CHECK_FALSE(disk.has("short"));

        disk.put("u:1", Json(1), 60, {"users"});
        disk.put("u:2", Json(2), 60, {"users"});
        disk.flushTag("users");
        NOVA_CHECK_FALSE(disk.has("u:1"));
        NOVA_CHECK_FALSE(disk.has("u:2"));

        FileSystem::removeAll(dir);
    }

NOVA_TEST_END()
