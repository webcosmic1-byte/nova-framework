// ============================================================
//  Database core tests — Connection, ResultSet, Value,
//  prepared statements (? binding) aur injection safety
//
//  Har test ":memory:" ya temp file par chalta hai — koi fixed path nahi.
// ============================================================

#include <nova/Database.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Test.hpp>

#include <cstdio>
#include <string>
#include <vector>

NOVA_TEST_MAIN("nova::Database (connection + statements)")
{
    // ---- 1. DbError ----
    {
        nova::DbError error("kuch galat", 19, "SELECT 1");
        NOVA_CHECK_STR_EQ(error.what(), "kuch galat");
        NOVA_CHECK_EQ(error.code(), 19);
        NOVA_CHECK_STR_EQ(error.sql(), "SELECT 1");

        nova::DbError plain("sirf message");
        NOVA_CHECK_EQ(plain.code(), 0);
        NOVA_CHECK_STR_EQ(plain.sql(), "");

        NOVA_CHECK_TRUE(std::string(std::runtime_error("x").what()) == "x");
    }

    // ---- 2. open / close / isOpen ----
    {
        nova::Connection db;
        NOVA_CHECK_FALSE(db.isOpen());
        NOVA_CHECK_THROWS(db.exec("SELECT 1"));          // band connection
        NOVA_CHECK_THROWS(db.query("SELECT 1"));

        db.open(":memory:");
        NOVA_CHECK_TRUE(db.isOpen());
        NOVA_CHECK_STR_EQ(db.driverName(), "sqlite");
        NOVA_CHECK_TRUE(db.driver() != nullptr);

        db.close();
        NOVA_CHECK_FALSE(db.isOpen());
        NOVA_CHECK_THROWS(db.exec("SELECT 1"));

        db.openSqlite(":memory:");                        // alias bhi chalta hai
        NOVA_CHECK_TRUE(db.isOpen());
    }

    // ---- 3. exec + query + lastInsertId + changes ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT, age INTEGER)");

        NOVA_CHECK_NO_THROW(db.exec("INSERT INTO users (name, age) VALUES ('Ram', 30)"));
        NOVA_CHECK_EQ(db.lastInsertId(), 1);
        NOVA_CHECK_EQ(db.changes(), 1);

        db.exec("INSERT INTO users (name, age) VALUES ('Sita', 25)");
        db.exec("INSERT INTO users (name, age) VALUES ('Mohan', 40)");
        NOVA_CHECK_EQ(db.lastInsertId(), 3);

        auto all = db.query("SELECT id, name, age FROM users ORDER BY id");
        NOVA_CHECK_EQ(all.rowCount(), 3);
        NOVA_CHECK_EQ(all.columnCount(), 3);
        NOVA_CHECK_STR_EQ(all.columnName(0), "id");
        NOVA_CHECK_STR_EQ(all.columnName(1), "name");
        NOVA_CHECK_STR_EQ(all.columnName(2), "age");
        NOVA_CHECK_TRUE(all.hasColumn("age"));
        NOVA_CHECK_FALSE(all.hasColumn("nope"));
        NOVA_CHECK_EQ(all.columnIndex("name"), 1);
        NOVA_CHECK_EQ(all.columnIndex("nope"), -1);
        NOVA_CHECK_STR_EQ(all.columnNames()[2], "age");

        // index se
        NOVA_CHECK_EQ(all.row(0).getInt(0), 1);
        NOVA_CHECK_STR_EQ(all.row(0).getString(1), "Ram");
        NOVA_CHECK_EQ(all.row(0).getInt(2), 30);
        // naam se
        NOVA_CHECK_EQ(all[1].getInt("id"), 2);
        NOVA_CHECK_STR_EQ(all[1].getString("name"), "Sita");
        NOVA_CHECK_EQ(all[2].getInt("age"), 40);
        NOVA_CHECK_EQ(all.row(2).size(), 3);
        NOVA_CHECK_FALSE(all.row(0).isNull("name"));

        // WHERE + ORDER BY DESC + LIMIT
        auto old = db.query("SELECT name FROM users WHERE age >= ? ORDER BY age DESC LIMIT 2", {30});
        NOVA_CHECK_EQ(old.rowCount(), 2);
        NOVA_CHECK_STR_EQ(old[0].getString(0), "Mohan");
        NOVA_CHECK_STR_EQ(old[1].getString(0), "Ram");

        // khaali result
        auto none = db.query("SELECT * FROM users WHERE id = ?", {999});
        NOVA_CHECK_EQ(none.rowCount(), 0);
        NOVA_CHECK_TRUE(none.empty());
        NOVA_CHECK_EQ(none.columnCount(), 3);

        // UPDATE / DELETE -> changes
        db.exec("UPDATE users SET age = age + 1 WHERE age > 30");
        NOVA_CHECK_EQ(db.changes(), 1);
        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM users").row(0).getInt("c"), 3);
    }

    // ---- 4. galat SQL -> DbError (sqlite code ke saath) ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");

        bool threw = false;
        int code = 0;
        std::string sqlText;
        try {
            db.exec("INSERT INTO missing_table (a) VALUES (1)");
        } catch (const nova::DbError& e) {
            threw = true;
            code = e.code();
            sqlText = e.sql();
            NOVA_CHECK_TRUE(std::string(e.what()).find("missing_table") != std::string::npos);
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_TRUE(code != 0);
        NOVA_CHECK_STR_EQ(sqlText, "INSERT INTO missing_table (a) VALUES (1)");

        NOVA_CHECK_THROWS(db.query("SELECT nope FROM t"));
        NOVA_CHECK_THROWS(db.exec("THIS IS NOT SQL"));
        NOVA_CHECK_NO_THROW(db.exec("SELECT 1"));         // connection zinda hai
    }

    // ---- 5. ResultSet bounds + Value types ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE vals (i INTEGER, d REAL, s TEXT, b BLOB, n TEXT)");
        const std::string blobText("abc");
        std::vector<unsigned char> blob(blobText.begin(), blobText.end());
        db.query("INSERT INTO vals (i, d, s, b, n) VALUES (?, ?, ?, ?, ?)",
                 {42, 3.5, "hello", nova::Value(blob), nullptr});

        auto rs = db.query("SELECT i, d, s, b, n FROM vals");
        NOVA_CHECK_EQ(rs.rowCount(), 1);
        auto row = rs.row(0);
        NOVA_CHECK_EQ(row.getInt("i"), 42);
        NOVA_CHECK_NEAR(row.getDouble("d"), 3.5, 1e-9);
        NOVA_CHECK_STR_EQ(row.getString("s"), "hello");
        NOVA_CHECK_TRUE(row.isNull("n"));
        NOVA_CHECK_TRUE(row.isNull(4));
        NOVA_CHECK_EQ(row.getInt("n"), 0);                 // NULL -> 0
        NOVA_CHECK_STR_EQ(row.getString("n"), "");
        NOVA_CHECK_TRUE(row.get("b").isBlob());
        NOVA_CHECK_EQ(row.get("b").toBlob().size(), 3);
        NOVA_CHECK_EQ(row.get("b").toBlob()[0], 'a');

        NOVA_CHECK_THROWS(row.get("no_such_column"));
        NOVA_CHECK_THROWS(row.get(99));
        NOVA_CHECK_THROWS(rs.row(5).getInt(0));
        NOVA_CHECK_THROWS(rs.columnName(99));
        NOVA_CHECK_TRUE(rs.columnName(0) == "i");

        nova::Value v(7);
        NOVA_CHECK_EQ(v.toInt(), 7);
        NOVA_CHECK_TRUE(v.isInt());
        NOVA_CHECK_TRUE(nova::Value(nullptr).isNull());
        NOVA_CHECK_TRUE(nova::Value(1.5).isDouble());
        NOVA_CHECK_TRUE(nova::Value("x").isText());
        NOVA_CHECK_STR_EQ(nova::Value(nullptr).toString(), "NULL");
        NOVA_CHECK_STR_EQ(nova::Value(7).toString(), "7");
        NOVA_CHECK_STR_EQ(nova::Value("x").toString(), "'x'");
        NOVA_CHECK_EQ(nova::Value("21").toInt(), 21);
        NOVA_CHECK_NEAR(nova::Value("2.5").toDouble(), 2.5, 1e-9);
        NOVA_CHECK_TRUE(nova::Value(5) == nova::Value(5));
        NOVA_CHECK_TRUE(nova::Value(5) != nova::Value(6));
        NOVA_CHECK_THROWS(nova::Value(5).toBlob());
    }

    // ---- 6. PreparedStatement: bind by index, step/execute, reset ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE items (id INTEGER PRIMARY KEY, name TEXT, qty INTEGER)");

        auto insert = db.prepare("INSERT INTO items (name, qty) VALUES (?, ?)");
        NOVA_CHECK_EQ(insert.parameterCount(), 2);
        insert.bind(1, "pen").bind(2, 3);
        NOVA_CHECK_EQ(insert.execute(), 1);
        NOVA_CHECK_EQ(db.lastInsertId(), 1);

        // wahi statement dobara — reset execute() khud karta hai
        insert.bind(1, "book").bind(2, 7);
        NOVA_CHECK_EQ(insert.execute(), 1);
        NOVA_CHECK_EQ(db.lastInsertId(), 2);

        // loop me reuse
        for (int i = 0; i < 3; ++i) {
            insert.bind(1, std::string("bulk") + std::to_string(i)).bind(2, i);
            NOVA_CHECK_EQ(insert.execute(), 1);
        }
        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM items").row(0).getInt("c"), 5);

        // SELECT via query(params)
        auto select = db.prepare("SELECT name, qty FROM items WHERE qty >= ? ORDER BY qty");
        NOVA_CHECK_EQ(select.columnCount(), 2);
        NOVA_CHECK_STR_EQ(select.columnNames()[0], "name");
        auto rs = select.query({3});
        NOVA_CHECK_EQ(rs.rowCount(), 2);                  // pen(3), book(7)
        NOVA_CHECK_STR_EQ(rs.row(0).getString("name"), "pen");
        NOVA_CHECK_EQ(rs.row(0).getInt("qty"), 3);
        NOVA_CHECK_EQ(rs.row(1).getInt(1), 7);
        NOVA_CHECK_STR_EQ(rs.row(1).getString("name"), "book");

        // dobara wahi statement, dusre param
        auto rs2 = select.query({7});
        NOVA_CHECK_EQ(rs2.rowCount(), 1);
        NOVA_CHECK_STR_EQ(rs2.row(0).getString(0), "book");

        // step() se manual iteration
        select.reset();
        select.bind(1, 0);
        int count = 0;
        std::string first;
        long long lastQty = 0;
        while (select.step()) {
            if (count == 0) first = select.getString(0);
            lastQty = select.getInt(1);
            ++count;
        }
        NOVA_CHECK_EQ(count, 5);
        NOVA_CHECK_STR_EQ(first, "bulk0");
        NOVA_CHECK_EQ(lastQty, 7);                        // aakhri row: book, qty 7

        // galat bind index -> DbError
        NOVA_CHECK_THROWS((insert.bind(0, 1)));
        NOVA_CHECK_THROWS((insert.bind(3, 1)));
        NOVA_CHECK_THROWS(select.value(99));

        // reset ke baad binding saaf: NOT NULL column me NULL -> error
        db.exec("CREATE TABLE strict_t (id INTEGER PRIMARY KEY, name TEXT NOT NULL)");
        auto strict = db.prepare("INSERT INTO strict_t (name) VALUES (?)");
        strict.bind(1, "ok");
        NOVA_CHECK_EQ(strict.execute(), 1);
        NOVA_CHECK_THROWS(strict.execute());               // ab binding khaali -> NULL
        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM strict_t").row(0).getInt("c"), 1);
    }

    // ---- 7. SQL injection: value hi rehti hai, SQL nahi banti ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");

        const std::string evil = "x'); DROP TABLE t; --";
        db.query("INSERT INTO t (name) VALUES (?)", {evil});
        db.query("INSERT INTO t (name) VALUES (?)", {"O'Brien"});
        db.query("INSERT INTO t (name) VALUES (?)", {"'; DELETE FROM t; --"});

        auto rs = db.query("SELECT name FROM t ORDER BY id");
        NOVA_CHECK_EQ(rs.rowCount(), 3);
        NOVA_CHECK_STR_EQ(rs.row(0).getString(0), evil);
        NOVA_CHECK_STR_EQ(rs.row(1).getString(0), "O'Brien");
        NOVA_CHECK_STR_EQ(rs.row(2).getString(0), "'; DELETE FROM t; --");

        // table zinda hai
        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM t").row(0).getInt("c"), 3);

        // statement ke through bhi wahi
        auto st = db.prepare("INSERT INTO t (name) VALUES (?)");
        st.bind(1, "a\" OR 1=1 --");
        NOVA_CHECK_EQ(st.execute(), 1);
        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM t").row(0).getInt("c"), 4);
        NOVA_CHECK_STR_EQ(db.query("SELECT name FROM t WHERE id = ?", {4}).row(0).getString(0),
                          "a\" OR 1=1 --");

        // quote wali value WHERE me bhi literal hi rehti hai
        auto hit = db.query("SELECT name FROM t WHERE name = ?", {evil});
        NOVA_CHECK_EQ(hit.rowCount(), 1);
        NOVA_CHECK_STR_EQ(hit.row(0).getString(0), evil);
    }

    // ---- 8. file database: data save rehta hai ----
    {
        const std::string path = nova::TempFile::uniquePath("nova_db") + ".db";
        {
            nova::Connection db;
            db.open(path);
            NOVA_CHECK_TRUE(db.isOpen());
            db.exec("CREATE TABLE notes (id INTEGER PRIMARY KEY, body TEXT)");
            db.query("INSERT INTO notes (body) VALUES (?)", {"pehla note"});
            db.close();
        }
        {
            nova::Connection db;
            db.open(path);
            auto rs = db.query("SELECT body FROM notes");
            NOVA_CHECK_EQ(rs.rowCount(), 1);
            NOVA_CHECK_STR_EQ(rs.row(0).getString("body"), "pehla note");
        }
        std::remove(path.c_str());
        NOVA_CHECK_TRUE(true);
    }

    // ---- 9. Driver interface + factory (sqlite, postgres, mysql) ----
    {
        auto drivers = nova::DriverFactory::available();
        NOVA_CHECK_EQ(drivers.size(), 3);
        NOVA_CHECK_STR_EQ(drivers[0], "sqlite");
        NOVA_CHECK_STR_EQ(drivers[1], "postgres");
        NOVA_CHECK_STR_EQ(drivers[2], "mysql");
        NOVA_CHECK_TRUE(nova::DriverFactory::supports("sqlite"));
        NOVA_CHECK_TRUE(nova::DriverFactory::supports("postgres"));
        NOVA_CHECK_TRUE(nova::DriverFactory::supports("mysql"));
        NOVA_CHECK_STR_EQ(std::string(nova::DriverFactory::create("postgres")->name()), "postgres");
        NOVA_CHECK_STR_EQ(std::string(nova::DriverFactory::create("mysql")->name()), "mysql");
        NOVA_CHECK_THROWS(nova::DriverFactory::create("oracle"));

        nova::SqliteDriver driver;
        NOVA_CHECK_STR_EQ(driver.name(), "sqlite");
        NOVA_CHECK_FALSE(driver.isOpen());
        NOVA_CHECK_THROWS(driver.exec("SELECT 1"));
        driver.open(":memory:");
        NOVA_CHECK_TRUE(driver.isOpen());
        driver.exec("CREATE TABLE d (n INTEGER)");
        driver.query("INSERT INTO d (n) VALUES (?)", {5});
        NOVA_CHECK_EQ(driver.query("SELECT n FROM d").row(0).getInt(0), 5);
        NOVA_CHECK_EQ(driver.changes(), 1);
        NOVA_CHECK_EQ(driver.lastInsertId(), 1);
        NOVA_CHECK_THROWS(driver.open(":memory:"));         // pehle se open
        driver.close();
        NOVA_CHECK_FALSE(driver.isOpen());

        nova::Connection viaDriver;
        viaDriver.openDriver("sqlite", ":memory:");
        NOVA_CHECK_TRUE(viaDriver.isOpen());
        NOVA_CHECK_STR_EQ(viaDriver.driverName(), "sqlite");
        NOVA_CHECK_THROWS(viaDriver.openDriver("mysql", ":memory:"));
        NOVA_CHECK_FALSE(viaDriver.isOpen());               // purani bhi band ho gayi
        NOVA_CHECK_THROWS(nova::Connection().open(""));     // khaali path
    }
}
NOVA_TEST_END()
