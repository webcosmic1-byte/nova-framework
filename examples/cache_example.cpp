// ============================================================
//  nova::Cache — chhota example (memory + file driver, TTL, tags)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_cache_example
// ============================================================

#include <nova/Cache.hpp>
#include <nova/File/FileSystem.hpp>
#include <nova/File/TempFile.hpp>

#include <iostream>

int main()
{
    // ---- memory driver ----
    {
        nova::Cache cache;
        cache.put("name", nova::Json("Nova"), 60);
        std::cout << "get        : " << cache.getString("name") << "\n";
        std::cout << "has        : " << (cache.has("name") ? "yes" : "no") << "\n";

        int calls = 0;
        auto price = cache.remember("price", 300, [&calls] {
            ++calls;
            return nova::Json(42);
        });
        std::cout << "remember   : " << price.toInt() << " (fn calls: " << calls << ")\n";

        std::cout << "increment  : " << cache.increment("hits") << ", "
                  << cache.increment("hits") << "\n";

        cache.put("user:1", nova::Json(1), 60, {"users"});
        cache.put("user:2", nova::Json(2), 60, {"users"});
        cache.flushTag("users");
        std::cout << "flushTag   : user:1 has = " << (cache.has("user:1") ? "yes" : "no") << "\n";
    }

    // ---- file driver ----
    {
        const std::string dir = nova::TempFile::uniquePath("nova-cache-example");
        nova::Cache disk = nova::Cache::file(dir);

        disk.put("hello", nova::Json("disk se"), 60);
        std::cout << "file cache : " << disk.getString("hello") << " (keys: " << disk.count() << ")\n";

        nova::FileSystem::removeAll(dir);
    }

    return 0;
}
