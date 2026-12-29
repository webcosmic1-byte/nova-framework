// ============================================================
//  database_drivers_example.cpp — Postgres + MySQL drivers (wire protocol)
//
//  Chalane ka tarika:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_database_drivers_example
//      ./build/example_database_drivers_example
//
//  Kya dikhta hai:
//    1. DSN parsing (postgres:// aur mysql://) — server ki zaroorat nahi
//    2. DriverFactory — teeno driver (sqlite, postgres, mysql)
//    3. `?` -> `$n` translation (Postgres) aur literal escaping (MySQL)
//    4. Band port par connect -> saaf DbError (crash/hang nahi)
//    5. Agar NOVA_EXAMPLE_PG_DSN / NOVA_EXAMPLE_MYSQL_DSN set ho to live query
//
//  Yaad rakho: TLS support nahi hai — connection plaintext TCP par jaata hai.
// ============================================================

#include <nova/Database.hpp>

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

int main()
{
    // ---- 1. DSN parsing ----
    nova::Dsn pg = nova::parseDsn("postgres://nova:secret@127.0.0.1:5432/app?sslmode=disable",
                                  "postgres", 5432);
    std::cout << "postgres DSN -> user=" << pg.user << " host=" << pg.host
              << " port=" << pg.port << " db=" << pg.database << "\n";

    nova::Dsn my = nova::parseDsn("mysql://nova:secret@127.0.0.1/app", "mysql", 3306);
    std::cout << "mysql DSN    -> user=" << my.user << " host=" << my.host
              << " port=" << my.port << " db=" << my.database << "\n";

    // ---- 2. DriverFactory ----
    std::cout << "available:";
    for (const std::string& name : nova::DriverFactory::available()) std::cout << " " << name;
    std::cout << "\n";

    // ---- 3. SQL translation ----
    std::cout << "pg sql:    "
              << nova::pg::translatePlaceholders("SELECT * FROM users WHERE name = ? AND age > ?")
              << "\n";
    const std::vector<nova::Value> params = {nova::Value("O'Brien"), nova::Value(18)};
    std::cout << "mysql sql: " << nova::mysql::bindParams("SELECT * FROM users WHERE name = ? AND age > ?",
                                                         params)
              << "\n";

    // ---- 4. band port par connect -> DbError (hang nahi hota) ----
    try {
        nova::Connection db;
        db.openPostgres("postgres://nova:secret@127.0.0.1:1/app");
        std::cout << "unexpected: connected\n";
    } catch (const nova::DbError& e) {
        std::cout << "postgres connect error (expected): " << e.what() << "\n";
    }

    try {
        nova::Connection db;
        db.openMySql("mysql://nova:secret@127.0.0.1:1/app");
        std::cout << "unexpected: connected\n";
    } catch (const nova::DbError& e) {
        std::cout << "mysql connect error (expected): " << e.what() << "\n";
    }

    // ---- 5. live query (sirf env var set ho to) ----
    const char* pgDsn = std::getenv("NOVA_EXAMPLE_PG_DSN");
    if (pgDsn != nullptr && *pgDsn != '\0') {
        nova::Connection db;
        db.openPostgres(pgDsn);
        auto rs = db.query("SELECT ?::text AS who, ?::int AS n", {nova::Value("nova"), nova::Value(7)});
        std::cout << "postgres row: " << rs.row(0).getString("who") << " / "
                  << rs.row(0).getInt("n") << "\n";
    } else {
        std::cout << "NOVA_EXAMPLE_PG_DSN not set -> live postgres query skipped\n";
    }

    const char* myDsn = std::getenv("NOVA_EXAMPLE_MYSQL_DSN");
    if (myDsn != nullptr && *myDsn != '\0') {
        nova::Connection db;
        db.openMySql(myDsn);
        auto rs = db.query("SELECT ? AS who, ? AS n", {nova::Value("nova"), nova::Value(7)});
        std::cout << "mysql row: " << rs.row(0).getString("who") << " / "
                  << rs.row(0).getInt("n") << "\n";
    } else {
        std::cout << "NOVA_EXAMPLE_MYSQL_DSN not set -> live mysql query skipped\n";
    }

    return 0;
}
