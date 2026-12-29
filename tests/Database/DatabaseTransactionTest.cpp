// ============================================================
//  Database core tests — transactions, savepoints aur query log
// ============================================================

#include <nova/Database.hpp>
#include <nova/Test.hpp>

#include <string>
#include <vector>

NOVA_TEST_MAIN("nova::Database (transactions + query log)")
{
    // ---- 1. begin / commit ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE accounts (id INTEGER PRIMARY KEY, name TEXT, balance INTEGER)");
        db.query("INSERT INTO accounts (name, balance) VALUES (?, ?)", {"Ram", 100});

        db.begin();
        db.query("INSERT INTO accounts (name, balance) VALUES (?, ?)", {"Sita", 50});
        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM accounts").row(0).getInt("c"), 2);
        db.commit();

        auto rs = db.query("SELECT name FROM accounts ORDER BY id");
        NOVA_CHECK_EQ(rs.rowCount(), 2);
        NOVA_CHECK_STR_EQ(rs.row(1).getString(0), "Sita");

        NOVA_CHECK_THROWS(db.commit());                   // koi transaction khuli nahi
    }

    // ---- 2. rollback sab kuch wapas le jaata hai ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");
        db.query("INSERT INTO t (name) VALUES (?)", {"pehla"});

        db.begin();
        db.query("INSERT INTO t (name) VALUES (?)", {"dusra"});
        db.exec("UPDATE t SET name = 'badla' WHERE id = 1");
        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM t").row(0).getInt("c"), 2);
        db.rollback();

        auto rs = db.query("SELECT name FROM t ORDER BY id");
        NOVA_CHECK_EQ(rs.rowCount(), 1);
        NOVA_CHECK_STR_EQ(rs.row(0).getString(0), "pehla");   // update bhi wapas

        // rollback ke baad naya kaam phir se chal jaata hai
        db.begin();
        db.query("INSERT INTO t (name) VALUES (?)", {"teesra"});
        db.commit();
        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM t").row(0).getInt("c"), 2);
    }

    // ---- 3. savepoint: rollbackTo pehle ka kaam rakhta hai ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE log (id INTEGER PRIMARY KEY, msg TEXT)");

        db.begin();
        db.query("INSERT INTO log (msg) VALUES (?)", {"step-1"});
        db.savepoint("sp1");
        db.query("INSERT INTO log (msg) VALUES (?)", {"step-2"});
        db.savepoint("sp2");
        db.query("INSERT INTO log (msg) VALUES (?)", {"step-3"});
        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM log").row(0).getInt("c"), 3);

        db.rollbackTo("sp2");                              // step-3 udd gaya
        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM log").row(0).getInt("c"), 2);

        db.rollbackTo("sp1");                              // step-2 bhi udd gaya
        auto rs = db.query("SELECT msg FROM log");
        NOVA_CHECK_EQ(rs.rowCount(), 1);
        NOVA_CHECK_STR_EQ(rs.row(0).getString(0), "step-1");

        db.releaseSavepoint("sp1");
        db.query("INSERT INTO log (msg) VALUES (?)", {"step-4"});
        db.commit();

        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM log").row(0).getInt("c"), 2);
        NOVA_CHECK_STR_EQ(db.query("SELECT msg FROM log WHERE id = 2").row(0).getString(0), "step-4");
    }

    // ---- 4. savepoint + poora rollback ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE t (n INTEGER)");

        db.begin();
        db.query("INSERT INTO t (n) VALUES (?)", {1});
        db.savepoint("outer");
        db.query("INSERT INTO t (n) VALUES (?)", {2});
        db.rollback();                                     // sab kuch wapas
        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM t").row(0).getInt("c"), 0);

        // galat savepoint naam -> DbError, connection zinda
        NOVA_CHECK_THROWS(db.savepoint(""));
        NOVA_CHECK_THROWS(db.savepoint("a b"));
        NOVA_CHECK_THROWS(db.savepoint("sp; DROP TABLE t"));
        NOVA_CHECK_THROWS(db.savepoint("1sp"));
        NOVA_CHECK_THROWS(db.releaseSavepoint("bad name"));
        NOVA_CHECK_THROWS(db.rollbackTo("bad-name"));
        NOVA_CHECK_NO_THROW(db.savepoint("sp_ok"));
        NOVA_CHECK_NO_THROW(db.releaseSavepoint("sp_ok"));
    }

    // ---- 5. query log: har statement record hota hai ----
    {
        nova::Connection db;
        db.open(":memory:");
        NOVA_CHECK_TRUE(db.logging());
        NOVA_CHECK_EQ(db.queryCount(), 0);
        NOVA_CHECK_EQ(db.log().size(), 0);
        NOVA_CHECK_NEAR(db.totalTimeMs(), 0.0, 1e-12);

        db.exec("CREATE TABLE items (id INTEGER PRIMARY KEY, name TEXT, price REAL)");
        NOVA_CHECK_EQ(db.queryCount(), 1);
        NOVA_CHECK_STR_EQ(db.log()[0].sql, "CREATE TABLE items (id INTEGER PRIMARY KEY, name TEXT, price REAL)");
        NOVA_CHECK_TRUE(db.log()[0].ok);
        NOVA_CHECK_TRUE(db.log()[0].milliseconds >= 0.0);
        NOVA_CHECK_EQ(db.log()[0].rows, 0);

        db.query("INSERT INTO items (name, price) VALUES (?, ?)", {"pen", 10.5});
        NOVA_CHECK_EQ(db.queryCount(), 2);
        const nova::QueryLogEntry& insertEntry = db.log()[1];
        NOVA_CHECK_STR_EQ(insertEntry.sql, "INSERT INTO items (name, price) VALUES (?, ?)");
        NOVA_CHECK_EQ(insertEntry.params.size(), 2);
        NOVA_CHECK_STR_EQ(insertEntry.params[0].toText(), "pen");
        NOVA_CHECK_NEAR(insertEntry.params[1].toDouble(), 10.5, 1e-9);
        NOVA_CHECK_EQ(insertEntry.rows, 1);
        NOVA_CHECK_TRUE(insertEntry.ok);

        auto rs = db.query("SELECT name, price FROM items WHERE price > ?", {5});
        NOVA_CHECK_EQ(rs.rowCount(), 1);
        NOVA_CHECK_EQ(db.log()[2].rows, 1);                // SELECT me rows ki ginti
        NOVA_CHECK_STR_EQ(db.log()[2].params[0].toString(), "5");
        NOVA_CHECK_EQ(db.log()[2].params.size(), 1);

        // prepared statement bhi log hota hai
        auto st = db.prepare("INSERT INTO items (name, price) VALUES (?, ?)");
        st.bind(1, "book").bind(2, 99.0);
        NOVA_CHECK_EQ(st.execute(), 1);
        NOVA_CHECK_EQ(db.queryCount(), 4);
        NOVA_CHECK_STR_EQ(db.log()[3].sql, "INSERT INTO items (name, price) VALUES (?, ?)");
        NOVA_CHECK_EQ(db.log()[3].rows, 1);
        NOVA_CHECK_EQ(db.log()[3].params.size(), 2);

        auto sel = db.prepare("SELECT name FROM items WHERE price < ?");
        auto selRs = sel.query({50});
        NOVA_CHECK_EQ(selRs.rowCount(), 1);
        NOVA_CHECK_EQ(db.log()[4].rows, 1);
        NOVA_CHECK_EQ(db.log()[4].params.size(), 1);

        // total time sab entries ka jod hai
        double sum = 0.0;
        for (const nova::QueryLogEntry& entry : db.log()) sum += entry.milliseconds;
        NOVA_CHECK_NEAR(db.totalTimeMs(), sum, 1e-9);
        NOVA_CHECK_TRUE(db.totalTimeMs() > 0.0);
        NOVA_CHECK_EQ(db.log().size(), 5);

        // transactions bhi log me aate hain
        db.begin();
        db.commit();
        NOVA_CHECK_EQ(db.queryCount(), 7);
        NOVA_CHECK_STR_EQ(db.log()[5].sql, "BEGIN");
        NOVA_CHECK_STR_EQ(db.log()[6].sql, "COMMIT");

        // fail hui statement bhi entry banati hai (ok = false + error)
        NOVA_CHECK_THROWS(db.query("SELECT * FROM nope"));
        NOVA_CHECK_EQ(db.queryCount(), 8);
        const nova::QueryLogEntry& bad = db.log()[7];
        NOVA_CHECK_FALSE(bad.ok);
        NOVA_CHECK_TRUE(!bad.error.empty());
        NOVA_CHECK_STR_EQ(bad.sql, "SELECT * FROM nope");

        // summary line me sql + params aate hain
        NOVA_CHECK_TRUE(db.log()[1].summary().find("'pen'") != std::string::npos);
        NOVA_CHECK_TRUE(db.log()[7].summary().find("ERROR") != std::string::npos);

        // clear
        db.clearLog();
        NOVA_CHECK_EQ(db.queryCount(), 0);
        NOVA_CHECK_EQ(db.log().size(), 0);
        NOVA_CHECK_NEAR(db.totalTimeMs(), 0.0, 1e-12);
    }

    // ---- 6. logging on/off + callback ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE t (n INTEGER)");
        db.clearLog();

        db.setLogging(false);
        NOVA_CHECK_FALSE(db.logging());
        db.query("INSERT INTO t (n) VALUES (?)", {1});
        db.query("INSERT INTO t (n) VALUES (?)", {2});
        NOVA_CHECK_EQ(db.queryCount(), 0);                 // kuch record nahi hua
        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM t").row(0).getInt("c"), 2);

        db.setLogging(true);
        NOVA_CHECK_TRUE(db.logging());
        db.query("INSERT INTO t (n) VALUES (?)", {3});
        NOVA_CHECK_EQ(db.queryCount(), 1);

        std::vector<std::string> seen;
        int failed = 0;
        db.setLogCallback([&](const nova::QueryLogEntry& entry) {
            seen.push_back(entry.sql);
            if (!entry.ok) ++failed;
        });
        db.query("SELECT n FROM t");
        db.exec("INSERT INTO t (n) VALUES (9)");
        NOVA_CHECK_THROWS(db.query("SELECT * FROM missing"));
        NOVA_CHECK_EQ(seen.size(), 3);
        NOVA_CHECK_STR_EQ(seen[0], "SELECT n FROM t");
        NOVA_CHECK_STR_EQ(seen[1], "INSERT INTO t (n) VALUES (9)");
        NOVA_CHECK_STR_EQ(seen[2], "SELECT * FROM missing");
        NOVA_CHECK_EQ(failed, 1);
        NOVA_CHECK_EQ(db.queryCount(), 4);                 // 1 (pehle) + 3 (callback wale)

        // callback band karne ke liye khaali function
        db.setLogCallback(nova::QueryLog::Callback());
        db.exec("INSERT INTO t (n) VALUES (10)");
        NOVA_CHECK_EQ(seen.size(), 3);
        NOVA_CHECK_EQ(db.queryCount(), 5);

        // QueryLog apne aap me bhi use ho sakta hai
        nova::QueryLog log;
        nova::QueryLogEntry entry;
        entry.sql = "SELECT 1";
        entry.milliseconds = 1.5;
        log.add(entry);
        entry.ok = false;
        entry.error = "boom";
        log.add(entry);
        NOVA_CHECK_EQ(log.count(), 2);
        NOVA_CHECK_EQ(log.errorCount(), 1);
        NOVA_CHECK_NEAR(log.totalTimeMs(), 3.0, 1e-9);   // dono entries 1.5 ms
        log.setEnabled(false);
        log.add(entry);
        NOVA_CHECK_EQ(log.count(), 2);
        log.setEnabled(true);
        log.clear();
        NOVA_CHECK_EQ(log.count(), 0);
    }
}
NOVA_TEST_END()
