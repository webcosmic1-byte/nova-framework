// ============================================================
//  database_example.cpp — Nova Database core ka chalta hua example
//
//  Build:  cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//          cmake --build build --target example_database_example
//  Run:    ./build/example_database_example
//
//  Dikhaata hai: connection, exec/query, ? binding (injection safe),
//  prepared statement reuse, transactions + savepoint, query log.
// ============================================================

#include <nova/Database.hpp>

#include <iostream>
#include <string>

int main()
{
    // ---- 1. connection ----
    nova::Connection db;
    db.open(":memory:");                       // RAM ka database
    std::cout << "driver: " << db.driverName() << ", open: " << db.isOpen() << "\n";

    db.exec("CREATE TABLE users ("
            "id INTEGER PRIMARY KEY, "
            "name TEXT NOT NULL, "
            "age INTEGER, "
            "score REAL)");

    // ---- 2. ? binding — value data hi rehti hai ----
    db.query("INSERT INTO users (name, age, score) VALUES (?, ?, ?)", {"Ram", 30, 88.5});
    db.query("INSERT INTO users (name, age, score) VALUES (?, ?, ?)", {"Sita", 25, 91.0});

    const std::string evil = "x'); DROP TABLE users; --";
    db.query("INSERT INTO users (name, age, score) VALUES (?, ?, ?)", {evil, 20, nullptr});
    std::cout << "last insert id: " << db.lastInsertId() << "\n";

    // ---- 3. query + ResultSet (naam se aur index se) ----
    auto rs = db.query("SELECT id, name, age, score FROM users ORDER BY id");
    std::cout << "rows: " << rs.rowCount() << ", columns: " << rs.columnCount() << "\n";
    for (std::size_t i = 0; i < rs.rowCount(); ++i) {
        auto row = rs.row(i);
        std::cout << "  " << row.getInt("id") << " | " << row.getString("name") << " | age "
                  << row.getInt(2) << " | score " << (row.isNull("score") ? -1.0 : row.getDouble("score"))
                  << "\n";
    }
    // table zinda hai — injection nahi chala
    std::cout << "users table me: " << db.query("SELECT COUNT(*) AS c FROM users").row(0).getInt("c")
              << " rows\n";

    // ---- 4. prepared statement, loop me reuse ----
    auto insert = db.prepare("INSERT INTO users (name, age, score) VALUES (?, ?, ?)");
    for (int i = 0; i < 3; ++i) {
        insert.bind(1, "bulk-" + std::to_string(i)).bind(2, 40 + i).bind(3, 50.0 + i);
        insert.execute();
    }

    auto byAge = db.prepare("SELECT name FROM users WHERE age >= ? ORDER BY age LIMIT ?");
    auto old = byAge.query({30, 3});
    std::cout << "age >= 30: ";
    for (std::size_t i = 0; i < old.rowCount(); ++i) std::cout << old.row(i).getString(0) << " ";
    std::cout << "\n";

    // ---- 5. transaction + rollback ----
    db.begin();
    db.exec("UPDATE users SET age = 0");
    std::cout << "transaction ke andar age 0 wale: "
              << db.query("SELECT COUNT(*) AS c FROM users WHERE age = 0").row(0).getInt(0) << "\n";
    db.rollback();                             // sab wapas
    std::cout << "rollback ke baad age 0 wale: "
              << db.query("SELECT COUNT(*) AS c FROM users WHERE age = 0").row(0).getInt(0) << "\n";

    // ---- 6. savepoint — thoda kaam rakho, thoda udao ----
    db.begin();
    db.query("INSERT INTO users (name, age) VALUES (?, ?)", {"step-1", 1});
    db.savepoint("sp1");
    db.query("INSERT INTO users (name, age) VALUES (?, ?)", {"step-2", 2});
    db.rollbackTo("sp1");                      // step-2 gaya, step-1 bacha
    db.releaseSavepoint("sp1");
    db.commit();
    std::cout << "savepoint ke baad total: "
              << db.query("SELECT COUNT(*) AS c FROM users").row(0).getInt(0) << "\n";

    // ---- 7. query log / profiling ----
    db.clearLog();
    db.query("SELECT name FROM users WHERE age > ?", {18});
    std::cout << "logged statements: " << db.queryCount() << ", total "
              << db.totalTimeMs() << " ms\n";
    for (const nova::QueryLogEntry& entry : db.log()) {
        std::cout << "  [" << (entry.ok ? "ok" : "ERR") << "] " << entry.milliseconds << " ms  "
                  << entry.summary() << "\n";
    }

    // callback se live profiling
    db.setLogCallback([](const nova::QueryLogEntry& entry) {
        std::cout << "  (live) " << entry.milliseconds << " ms " << entry.sql << "\n";
    });
    db.exec("DELETE FROM users WHERE age IS NULL");
    db.setLogCallback(nova::QueryLog::Callback());

    // ---- 8. error ----
    try {
        db.exec("INSERT INTO missing_table (a) VALUES (1)");
    } catch (const nova::DbError& e) {
        std::cout << "DbError: " << e.what() << " (code " << e.code() << ")\n";
    }

    db.close();
    std::cout << "done.\n";
    return 0;
}
