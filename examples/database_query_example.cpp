// ============================================================
//  database_query_example.cpp — QueryBuilder + ConnectionPool ka example
//
//  Build:  cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//          cmake --build build --target example_database_query_example
//  Run:    ./build/example_database_query_example
//
//  Dikhaata hai: table()/select()/where()/whereIn()/join()/groupBy(),
//  toSql() + bindings() (bina DB), insert/update/delete, count/exists,
//  injection-safe bindings, aur ConnectionPool (RAII PooledConnection,
//  reconnect, stats).
// ============================================================

#include <nova/Database.hpp>
#include <nova/File/TempFile.hpp>

#include <cstdio>
#include <iostream>
#include <string>

int main()
{
    // ---- 1. SQL bina DB chalaye dekho (bindings alag rehti hain) ----
    nova::QueryBuilder preview;
    preview.table("users").select("id", "name").where("age", ">=", 18).orderBy("name").limit(5);
    std::cout << "SQL:      " << preview.toSql() << "\n";
    std::cout << "bindings: " << preview.bindings().size() << " (age = "
              << preview.bindings()[0].toString() << ")\n";

    const std::string evil = "x'); DROP TABLE users; --";
    nova::QueryBuilder safe;
    safe.table("users").where("name", evil);
    std::cout << "injection wali value SQL me nahi jaati: " << safe.toSql() << "\n";

    // ---- 2. asli DB par builder ----
    nova::Connection db;
    db.open(":memory:");
    db.exec("CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT, age INTEGER, city TEXT)");
    db.exec("CREATE TABLE orders (id INTEGER PRIMARY KEY, user_id INTEGER, total REAL)");

    const long long ram = db.table("users").insert(nova::QueryRow{{"name", "Ram"}, {"age", 30}, {"city", "Delhi"}});
    db.table("users").insert(nova::QueryRow{{"name", "Sita"}, {"age", 25}, {"city", "Mumbai"}});
    db.table("users").insert(nova::QueryRow{{"name", "Shyam"}, {"age", 17}, {"city", "Delhi"}});
    // multi-row insert ek hi statement me
    db.table("users").insertRows({nova::QueryRow{{"name", "Geeta"}, {"age", 40}, {"city", "Pune"}},
                                  nova::QueryRow{{"name", evil}, {"age", 20}, {"city", "Delhi"}}});
    std::cout << "Ram ka id: " << ram << ", users: " << db.table("users").count() << "\n";

    db.table("orders").insert(nova::QueryRow{{"user_id", ram}, {"total", 250.0}});
    db.table("orders").insert(nova::QueryRow{{"user_id", ram}, {"total", 100.0}});

    // ---- 3. select + where + order + limit ----
    auto rs = db.table("users")
                  .select("id", "name", "age")
                  .where("age", ">=", 18)
                  .orderBy("age", nova::QueryBuilder::Order::Desc)
                  .limit(3)
                  .get();
    std::cout << "adult (top 3):\n";
    for (std::size_t i = 0; i < rs.rowCount(); ++i)
        std::cout << "  " << rs.row(i).getInt("id") << " | " << rs.row(i).getString("name") << " | "
                  << rs.row(i).getInt("age") << "\n";

    // ---- 4. orWhere / whereIn / whereNull / whereRaw ----
    std::vector<nova::Value> cities;
    cities.push_back("Delhi");
    cities.push_back("Mumbai");
    std::cout << "Delhi ya Mumbai: " << db.table("users").whereIn("city", cities).count() << "\n";
    std::cout << "18+ aur (Delhi ya Mumbai): "
              << db.table("users").where("age", ">=", 18).whereIn("city", cities).count() << "\n";
    std::cout << "age > 35 ya age < 18: "
              << db.table("users").whereRaw("age > ? OR age < ?", {35, 18}).count() << "\n";

    // ---- 5. join + groupBy + having ----
    auto totals = db.table("users")
                      .select("users.name")
                      .join("orders", "users.id", "=", "orders.user_id")
                      .groupBy("users.name")
                      .havingRaw("SUM(orders.total) > ?", {200.0})
                      .orderBy("users.name")
                      .get();
    std::cout << "200+ kharch wale: ";
    for (std::size_t i = 0; i < totals.rowCount(); ++i) std::cout << totals.row(i).getString("name") << " ";
    std::cout << "\n";

    // ---- 6. update / delete (affected rows) ----
    const long long bumped = db.table("users").where("age", "<", 18).update(nova::QueryRow{{"city", "Junior"}});
    std::cout << "update hui rows: " << bumped << ", Junior me: "
              << db.table("users").where("city", "Junior").count() << "\n";
    const long long removed = db.table("users").where("name", evil).remove();
    std::cout << "delete hui rows: " << removed << ", bache: " << db.table("users").count()
              << ", koi hai kya: " << (db.table("users").exists() ? "haan" : "nahi") << "\n";

    // ---- 7. ConnectionPool (file DB par) ----
    const std::string path = nova::TempFile::uniquePath("nova_pool_example") + ".db";
    {
        nova::ConnectionPool pool(path, 3);
        {
            auto conn = pool.acquire();            // RAII handle
            conn->exec("CREATE TABLE notes (id INTEGER PRIMARY KEY, body TEXT)");
            conn->table("notes").insert(nova::QueryRow{{"body", "pehla note"}});
        }                                        // scope khatam -> connection wapas
        std::cout << "pool: size=" << pool.size() << " inUse=" << pool.inUse() << " idle=" << pool.idle()
                  << "\n";

        {
            auto conn = pool.acquire();            // wahi connection dobara milta hai
            std::cout << "note: " << conn->table("notes").first().row(0).getString("body") << "\n";
            conn.connection().close();             // jaan-bujh kar band
        }
        {
            auto conn = pool.acquire();            // pool khud reconnect kar deta hai
            std::cout << "reconnect ke baad open: " << conn->isOpen()
                      << ", reconnects=" << pool.reconnects() << "\n";
        }
        pool.closeAll();
        std::cout << "closeAll ke baad: size=" << pool.size() << " idle=" << pool.idle() << "\n";
    }
    std::remove(path.c_str());

    std::cout << "query log: " << db.queryCount() << " statements, " << db.totalTimeMs() << " ms\n";
    return 0;
}
