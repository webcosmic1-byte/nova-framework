// ============================================================
//  Database bugfix regression tests (33 findings, database.md)
//
//  Har test ":memory:" ya nova::TempFile::uniquePath par chalta hai —
//  koi fixed path nahi, koi live server nahi.
// ============================================================

#include <nova/Database.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Test.hpp>

#include <cstdio>
#include <ctime>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

bool has(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

class Profile : public nova::Model {
public:
    std::string table() const override { return "profiles"; }
    bool timestamps() const override { return false; }
};

class Account : public nova::Model {
public:
    std::string table() const override { return "accounts"; }
};

// Seeder jo non-std::exception throw karta hai (bug #22)
class ThrowingSeeder : public nova::Seeder {
public:
    explicit ThrowingSeeder(std::string name) : nova::Seeder(std::move(name)) {}
    void run(nova::Connection&) override { throw 42; }
};

}  // namespace

NOVA_TEST_MAIN("nova::Database bugfixes (database.md)")
{
    // ---- #9 Schema::literal() double precision (6 -> 17 digits) ----
    {
        NOVA_CHECK_STR_EQ(nova::Schema::literal(nova::Value(0.123456789)), "0.123456789");
        NOVA_CHECK_STR_EQ(nova::Schema::literal(nova::Value(1.5)), "1.5");
    }

    // ---- #8 onDelete() whitelist ----
    {
        nova::Table ok("t");
        ok.increments("id");
        ok.integer("u").nullable().references("users", "id").onDelete("cascade");  // case-insensitive
        NOVA_CHECK(has(ok.toSql(), "ON DELETE CASCADE"));

        const auto badOnDelete = [](const std::string& action) {
            nova::Table table("t");
            table.increments("id");
            table.integer("u").nullable().onDelete(action);
        };
        NOVA_CHECK_THROWS(badOnDelete("CASCADE); DROP TABLE users; --"));
        NOVA_CHECK_THROWS(badOnDelete("MELT"));
    }

    // ---- #28 Table::raw() type string validation ----
    {
        nova::Table ok("t");
        ok.increments("id");
        ok.raw("extra", "VARCHAR(5)").nullable();
        NOVA_CHECK(has(ok.toSql(), "VARCHAR(5)"));

        NOVA_CHECK_THROWS(nova::Table("t").raw("x", "INT); DROP TABLE users; --"));
        NOVA_CHECK_THROWS(nova::Table("t").raw("x", "INT DEFAULT 'a'"));
    }

    // ---- #3 postgres boolean DEFAULT TRUE/FALSE, sqlite/mysql 1/0 ----
    {
        nova::Dialect pg = nova::Dialect::forDriver("postgres");
        const auto bp = [](nova::Table& t) {
            t.increments();
            t.boolean("active").defaultTo(true);
            t.boolean("retired").defaultTo(false);
        };
        const std::vector<std::string> stmts = nova::Schema::createStatements(pg, "users", bp);
        const std::string create = stmts[0];
        NOVA_CHECK(has(create, "\"active\" BOOLEAN DEFAULT TRUE"));
        NOVA_CHECK(has(create, "\"retired\" BOOLEAN DEFAULT FALSE"));
        NOVA_CHECK(!has(create, "DEFAULT 1"));

        nova::Dialect lite = nova::Dialect::forDriver("sqlite");
        const auto bp2 = [](nova::Table& t) {
            t.increments();
            t.boolean("active").defaultTo(true);
        };
        const std::vector<std::string> stmts2 = nova::Schema::createStatements(lite, "users", bp2);
        NOVA_CHECK(has(stmts2[0], "\"active\" BOOLEAN DEFAULT 1"));
    }

    // ---- #24 supportsAddAutoIncrement(): MySQL allowed, SQLite not ----
    {
        NOVA_CHECK_TRUE(nova::Dialect::forDriver("mysql").supportsAddAutoIncrement());
        NOVA_CHECK_TRUE(nova::Dialect::forDriver("postgres").supportsAddAutoIncrement());
        NOVA_CHECK_FALSE(nova::Dialect::forDriver("sqlite").supportsAddAutoIncrement());
    }

    // ---- #23 DriverFactory aur Dialect::forDriver "mariadb" par sahmant ----
    {
        NOVA_CHECK_TRUE(nova::DriverFactory::supports("mariadb"));
        std::unique_ptr<nova::Driver> driver = nova::DriverFactory::create("mariadb");
        NOVA_CHECK_TRUE(driver != nullptr);
        NOVA_CHECK_STR_EQ(driver->name(), "mysql");
        NOVA_CHECK_STR_EQ(nova::Dialect::forDriver("mariadb").name(), "mysql");
    }

    // ---- #12 max_packet_size 16 MiB little-endian (00 00 00 01) ----
    {
        const std::string packet = nova::mysql::sslRequestPacket(0x0000820bu);
        NOVA_CHECK_EQ(packet.size(), static_cast<std::size_t>(32));
        NOVA_CHECK_EQ(static_cast<unsigned char>(packet[4]), static_cast<unsigned char>(0));
        NOVA_CHECK_EQ(static_cast<unsigned char>(packet[5]), static_cast<unsigned char>(0));
        NOVA_CHECK_EQ(static_cast<unsigned char>(packet[6]), static_cast<unsigned char>(0));
        NOVA_CHECK_EQ(static_cast<unsigned char>(packet[7]), static_cast<unsigned char>(1));
    }

    // ---- #4 MySQL text-protocol escaping: `''` doubling (NO_BACKSLASH_ESCAPES me bhi safe) ----
    {
        NOVA_CHECK_STR_EQ(nova::mysql::escapeString("O'Brien"), "O''Brien");
        NOVA_CHECK_STR_EQ(nova::mysql::escapeString("a\\b"), "a\\\\b");
        const std::vector<nova::Value> params = {nova::Value("x'); DROP TABLE t; --")};
        const std::string sql = nova::mysql::bindParams("SELECT * FROM t WHERE n = ?", params);
        NOVA_CHECK(has(sql, "x''); DROP TABLE t; --"));
        // quote ka koi bhi literal backslash-escape par depend nahi karta
        NOVA_CHECK(!has(sql, "\\'"));
    }

    // ---- #15 pg::base64Decode() unsigned accumulator (SCRAM salt) ----
    {
        // 32-char base64 salt — pehle signed int ka shift overflow (UB) hota tha
        const std::string serverFirst = "r=nonce,s=QSXCR+Q6sek8bf92QSXCR+Q6sek8bf92,i=4096";
        const nova::pg::ScramServerFirst parsed = nova::pg::parseScramServerFirst(serverFirst);
        NOVA_CHECK_EQ(parsed.iterations, 4096);
        NOVA_CHECK_EQ(parsed.salt.size(), static_cast<std::size_t>(24));   // 32 base64 chars
    }

    // ---- #25 pg::parseDataRow() truncated packet -> DbError ----
    {
        std::vector<nova::pg::ColumnDesc> columns(1);
        columns[0].name = "name";
        columns[0].typeOid = 25;

        std::string payload;
        nova::pg::putInt16(payload, 1);
        nova::pg::putInt32(payload, 40);       // declared length packet se bahar
        payload += "abc";
        NOVA_CHECK_THROWS(nova::pg::parseDataRow(payload, columns));

        std::string good;
        nova::pg::putInt16(good, 1);
        nova::pg::putInt32(good, 3);
        good += "abc";
        const std::vector<nova::Value> values = nova::pg::parseDataRow(good, columns);
        NOVA_CHECK_EQ(values.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(values[0].toText(), "abc");
    }

    // ---- #16 DSN: password me '/' hone par bhi sahi parse ----
    {
        const nova::Dsn parsed = nova::parseDsn("postgres://u:p/w@dbhost:5433/mydb", "postgres", 5432);
        NOVA_CHECK_STR_EQ(parsed.host, "dbhost");
        NOVA_CHECK_EQ(parsed.port, 5433);
        NOVA_CHECK_STR_EQ(parsed.user, "u");
        NOVA_CHECK_STR_EQ(parsed.password, "p/w");
        NOVA_CHECK_STR_EQ(parsed.database, "mydb");

        const nova::Dsn plain = nova::parseDsn("postgres://u:p@host/db", "postgres", 5432);
        NOVA_CHECK_STR_EQ(plain.database, "db");
    }

    // ---- #30 ResultSet::Row temporary / move / clear ke baad bhi zinda ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");
        db.query("INSERT INTO t (name) VALUES (?)", {"Ram"});

        // temporary ResultSet se nikala Row (pehle dangling pointer tha)
        nova::ResultSet::Row row = db.query("SELECT id, name FROM t").row(0);
        NOVA_CHECK_EQ(row.getInt("id"), 1);
        NOVA_CHECK_STR_EQ(row.getString("name"), "Ram");
        NOVA_CHECK_EQ(row.size(), static_cast<std::size_t>(2));

        nova::ResultSet rs = db.query("SELECT id, name FROM t");
        nova::ResultSet::Row view = rs.row(0);
        nova::ResultSet moved = std::move(rs);
        NOVA_CHECK_STR_EQ(view.getString(1), "Ram");
        moved.clear();
        NOVA_CHECK_STR_EQ(view.getString(1), "Ram");     // clear ke baad bhi safe
        NOVA_CHECK_EQ(moved.rowCount(), static_cast<std::size_t>(0));

        NOVA_CHECK_THROWS(rs.row(0).get(0));             // moved-from set me row nahi
    }

    // ---- #1/#5/#31/#32 PreparedStatement contract ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE items (id INTEGER PRIMARY KEY, name TEXT, qty INTEGER)");
        db.query("INSERT INTO items (name, qty) VALUES (?, ?)", {"pen", 3});

        // #1 query() ke ResultSet me column naam hain (step ke baad padhe jaate hain)
        auto select = db.prepare("SELECT name, qty FROM items WHERE qty >= ?");
        nova::ResultSet rs = select.query({0});
        NOVA_CHECK_EQ(rs.columnCount(), static_cast<std::size_t>(2));
        NOVA_CHECK_EQ(rs.rowCount(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(rs.row(0).getString("name"), "pen");

        // #5 reset ke baad bina binding chalana: chupchaap NULL nahi, DbError
        NOVA_CHECK_THROWS(select.query());
        select.bind(1, 0);
        NOVA_CHECK_EQ(select.query().rowCount(), static_cast<std::size_t>(1));
        NOVA_CHECK_THROWS(select.query());               // ab binding phir khaali

        // #31 moved-from statement -> DbError, crash nahi
        auto st = db.prepare("SELECT qty FROM items");
        nova::PreparedStatement taken = std::move(st);
        NOVA_CHECK_THROWS(st.value(0));
        NOVA_CHECK_EQ(taken.columnCount(), static_cast<std::size_t>(1));

        // #32 bind index bounds (0 aur parameterCount se bada)
        auto ins = db.prepare("INSERT INTO items (name) VALUES (?)");
        NOVA_CHECK_THROWS(ins.bind(0, 1));
        NOVA_CHECK_THROWS(ins.bind(2, 1));
        ins.bind(1, "book");
        NOVA_CHECK_EQ(ins.execute(), 1);
    }

    // ---- #7 QueryLog callback ko vector element ka reference nahi milta ----
    {
        nova::QueryLog log;
        const nova::QueryLogEntry* seen = nullptr;
        std::string seenSql;
        log.setCallback([&seen, &seenSql](const nova::QueryLogEntry& entry) {
            seen = &entry;
            seenSql = entry.sql;
        });
        nova::QueryLogEntry entry;
        entry.sql = "SELECT 1";
        entry.ok = true;
        log.add(entry);
        NOVA_CHECK_TRUE(seen != nullptr);
        NOVA_CHECK_TRUE(seen != &log.entries()[0]);      // copy mila, entry ka reference nahi
        NOVA_CHECK_STR_EQ(seenSql, "SELECT 1");
    }

    // ---- #2 LIMIT -1 sirf SQLite ke liye ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE t (id INTEGER PRIMARY KEY)");
        nova::QueryBuilder qb(db);
        qb.table("t").offset(2);
        const std::string sql = qb.toSql();
        NOVA_CHECK(has(sql, "LIMIT -1"));
        NOVA_CHECK(has(sql, "OFFSET 2"));

        // dialect pata na ho (null connection) to bhi SQLite-safe behaviour
        nova::QueryBuilder unknown(static_cast<nova::Connection*>(nullptr));
        unknown.table("t").offset(2);
        NOVA_CHECK(has(unknown.toSql(), "LIMIT -1"));
    }

    // ---- #29 Schema::hasColumn() column naam validate karta hai ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE t (id INTEGER PRIMARY KEY)");
        NOVA_CHECK_TRUE(nova::Schema::hasColumn(db, "t", "id"));
        NOVA_CHECK_FALSE(nova::Schema::hasColumn(db, "t", "nope"));
        NOVA_CHECK_THROWS(nova::Schema::hasColumn(db, "t", ""));
        NOVA_CHECK_THROWS(nova::Schema::hasColumn(db, "t", "a b"));
    }

    // ---- #21 driver-level savepoint() bhi naam validate karta hai ----
    {
        nova::SqliteDriver driver;
        driver.open(":memory:");
        driver.savepoint("sp1");
        driver.releaseSavepoint("sp1");
        NOVA_CHECK_THROWS(driver.savepoint("x; DROP TABLE t; --"));
        NOVA_CHECK_THROWS(driver.rollbackTo(""));
    }

    // ---- #17 sqlite3_close_v2: zinda statement ke saath close() ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");
        db.query("INSERT INTO t (name) VALUES (?)", {"Ram"});
        auto st = db.prepare("SELECT name FROM t");
        db.close();
        // close_v2 ne handle defer kiya — statement abhi bhi chal sakta hai
        NOVA_CHECK_TRUE(st.step());
        NOVA_CHECK_STR_EQ(st.getString(0), "Ram");
        NOVA_CHECK_FALSE(st.step());
    }

    // ---- #18 loadHasOne() ek parent = ek row ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE profiles (id INTEGER PRIMARY KEY AUTOINCREMENT, "
                "user_id INTEGER, bio TEXT)");
        Profile p1;
        p1.set("user_id", 1).set("bio", "pehla");
        p1.save(db);
        Profile p2;
        p2.set("user_id", 1).set("bio", "doosra");
        p2.save(db);

        nova::Model parent;
        parent.set("id", 1);
        std::vector<nova::Model> parents;
        parents.push_back(parent);

        const std::vector<nova::Model> many =
            nova::Model::loadHasMany(db, parents, "profiles", "user_id");
        NOVA_CHECK_EQ(many.size(), static_cast<std::size_t>(2));

        const std::vector<nova::Model> one =
            nova::Model::loadHasOne(db, parents, "profiles", "user_id");
        NOVA_CHECK_EQ(one.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(one[0].getString("bio"), "pehla");
    }

    // ---- #19 Model::save() fail hone par updated_at nahi badalta ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE accounts (id INTEGER PRIMARY KEY AUTOINCREMENT, "
                "email TEXT UNIQUE, name TEXT, created_at TEXT, updated_at TEXT)");

        Account a;
        a.set("email", "a@example.com").set("name", "Ram");
        NOVA_CHECK_TRUE(a.save(db));

        // unique violation -> UPDATE fail
        Account other;
        other.set("email", "b@example.com").set("name", "Sita");
        NOVA_CHECK_TRUE(other.save(db));

        a.set("updated_at", "2000-01-01 00:00:00");
        a.set("email", "b@example.com");
        NOVA_CHECK_THROWS(a.save(db));
        NOVA_CHECK_STR_EQ(a.getString("updated_at"), "2000-01-01 00:00:00");

        // theek update ke baad timestamp set hota hai
        a.set("email", "a2@example.com");
        NOVA_CHECK_TRUE(a.save(db));
        NOVA_CHECK_TRUE(a.getString("updated_at") != "2000-01-01 00:00:00");
    }

    // ---- #20 Faker::dateTime() kabhi future me nahi ----
    {
        nova::Faker faker(12345);
        const std::time_t now = std::time(nullptr);
        char buffer[32];
        std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", std::localtime(&now));
        const std::string nowText(buffer);

        for (int i = 0; i < 200; ++i) {
            NOVA_CHECK_TRUE(faker.dateTime(0) <= nowText);
            NOVA_CHECK_TRUE(faker.dateTime(30) <= nowText);
        }
    }

    // ---- #22 SeederRunner non-std::exception par stack_ leak nahi karta ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE t (id INTEGER PRIMARY KEY)");

        nova::SeederRunner runner;
        runner.add(std::unique_ptr<nova::Seeder>(new ThrowingSeeder("boom")));
        bool thrown = false;
        try {
            runner.run(db);
        } catch (...) {
            thrown = true;
        }
        NOVA_CHECK_TRUE(thrown);
        // dobara chalane par "nested loop" nahi, wahi original error
        NOVA_CHECK_THROWS(runner.run(db));
    }

    // ---- #6 ConnectionPool dead slot ko pool se hataata hai ----
    {
        const std::string path = nova::TempFile::uniquePath("nova_pool_dead") + ".db";
        nova::ConnectionPool pool(path, 1);
        {
            nova::PooledConnection conn = pool.acquire();
            conn->exec("CREATE TABLE t (id INTEGER PRIMARY KEY)");
            conn->close();                  // ab is connection ko revive nahi kiya ja sakta
        }
        std::remove(path.c_str());
        std::error_code ec;
        std::filesystem::create_directory(path, ec);   // path ab directory -> open fail

        bool poolExhausted = false;
        try {
            nova::PooledConnection conn = pool.acquire();
        } catch (const nova::DbError& error) {
            poolExhausted = has(error.what(), "pool exhausted");
        }
        NOVA_CHECK_FALSE(poolExhausted);    // dead slot leak hone par yahi aata tha

        std::filesystem::remove(path, ec);
    }
}

NOVA_TEST_END()
