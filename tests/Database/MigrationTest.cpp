// ============================================================
//  MigrationTest — nova::Migrator + nova::Migration
//
//  :memory: DB par: migrate / dobara migrate / rollback / reset /
//  status / pendingCount / appliedCount / version table / batch
//  numbering / up() throw -> kuch record nahi + transaction wapas /
//  custom Migration class / apna table naam.
// ============================================================

#include <nova/Database.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Test.hpp>

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace {

// apni class wali migration (base interface ka demo)
class CreateLogs : public nova::Migration {
public:
    std::string name() const override { return "003_create_logs"; }
    void up(nova::Connection& conn) override
    {
        nova::Schema::create(conn, "logs", [](nova::Table& t) {
            t.increments();
            t.text("line");
            t.timestamp("at").nullable();
        });
    }
    void down(nova::Connection& conn) override
    {
        nova::Schema::dropIfExists(conn, "logs");
    }
};

} // namespace

NOVA_TEST_MAIN("nova::Migrator (migrate / rollback / reset / status)")
{
    // ============================================================
    //  1. khaali migrator
    // ============================================================
    {
        nova::Connection db;
        db.open(":memory:");
        nova::Migrator m(db);
        NOVA_CHECK_STR_EQ(m.tableName(), "migrations");
        NOVA_CHECK_EQ(m.registeredCount(), 0u);
        NOVA_CHECK_EQ(m.appliedCount(), 0u);
        NOVA_CHECK_EQ(m.pendingCount(), 0u);
        NOVA_CHECK_EQ(m.migrate(), 0);
        NOVA_CHECK_EQ(m.rollback(), 0);            // khaali batch -> no-op
        NOVA_CHECK_EQ(m.reset(), 0);
        NOVA_CHECK_TRUE(nova::Schema::hasTable(db, "migrations"));   // migrate ne bana di
        NOVA_CHECK_EQ(m.lastBatch(), 0);
        NOVA_CHECK_EQ(m.batchCount(), 0);
        NOVA_CHECK_TRUE(m.status().empty());
        NOVA_CHECK_TRUE(m.repositorySql().find("CREATE TABLE IF NOT EXISTS \"migrations\"")
                        != std::string::npos);
        NOVA_CHECK_TRUE(m.repositorySql().find("\"migration\" TEXT NOT NULL UNIQUE")
                        != std::string::npos);
        NOVA_CHECK_TRUE(m.repositorySql().find("\"batch\" INTEGER NOT NULL") != std::string::npos);
        NOVA_CHECK_TRUE(m.repositorySql().find("\"ran_at\" TEXT NOT NULL") != std::string::npos);
        NOVA_CHECK_FALSE(m.isApplied("001_create_users"));
    }

    // ============================================================
    //  2. teen migrations: migrate -> rollback -> reset
    // ============================================================
    {
        nova::Connection db;
        db.open(":memory:");
        nova::Migrator m(db);

        m.add("001_create_users",
              [](nova::Connection& c) {
                  nova::Schema::create(c, "users", [](nova::Table& t) {
                      t.increments();
                      t.string("name", 80);
                      t.string("email").unique();
                  });
              },
              [](nova::Connection& c) { nova::Schema::dropIfExists(c, "users"); });

        m.add("002_add_age_to_users",
              [](nova::Connection& c) {
                  nova::Schema::table(c, "users", [](nova::Table& t) {
                      t.integer("age").defaultTo(0);
                  });
              },
              [](nova::Connection& c) {
                  nova::Schema::table(c, "users", [](nova::Table& t) { t.dropColumn("age"); });
              });

        m.add(std::make_unique<CreateLogs>());

        NOVA_CHECK_EQ(m.registeredCount(), 3u);
        NOVA_CHECK_EQ(m.registered().size(), 3u);
        NOVA_CHECK_STR_EQ(m.registered()[2], "003_create_logs");
        NOVA_CHECK_EQ(m.pendingCount(), 3u);
        NOVA_CHECK_EQ(m.appliedCount(), 0u);
        NOVA_CHECK_FALSE(nova::Schema::hasTable(db, "migrations"));   // abhi kuch chala hi nahi

        // ---- pehla migrate ----
        NOVA_CHECK_EQ(m.migrate(), 3);
        NOVA_CHECK_EQ(m.appliedCount(), 3u);
        NOVA_CHECK_EQ(m.pendingCount(), 0u);
        NOVA_CHECK_EQ(m.lastBatch(), 1);
        NOVA_CHECK_EQ(m.batchCount(), 1);
        NOVA_CHECK_TRUE(nova::Schema::hasTable(db, "users"));
        NOVA_CHECK_TRUE(nova::Schema::hasColumn(db, "users", "age"));
        NOVA_CHECK_TRUE(nova::Schema::hasTable(db, "logs"));
        NOVA_CHECK_TRUE(m.isApplied("001_create_users"));
        NOVA_CHECK_TRUE(m.isApplied("003_create_logs"));
        NOVA_CHECK_FALSE(m.isApplied("nope"));

        // ---- dobara migrate: kuch nahi ----
        NOVA_CHECK_EQ(m.migrate(), 0);
        NOVA_CHECK_EQ(m.appliedCount(), 3u);
        NOVA_CHECK_EQ(m.lastBatch(), 1);

        // ---- version table ka data ----
        auto rows = db.query("SELECT migration, batch, ran_at FROM migrations ORDER BY id");
        NOVA_CHECK_EQ(rows.rowCount(), 3u);
        NOVA_CHECK_STR_EQ(rows.row(0).getString("migration"), "001_create_users");
        NOVA_CHECK_STR_EQ(rows.row(1).getString("migration"), "002_add_age_to_users");
        NOVA_CHECK_STR_EQ(rows.row(2).getString("migration"), "003_create_logs");
        NOVA_CHECK_EQ(rows.row(0).getInt("batch"), 1);
        NOVA_CHECK_EQ(rows.row(2).getInt("batch"), 1);
        NOVA_CHECK_TRUE(rows.row(0).getString("ran_at").size() >= 10u);
        NOVA_CHECK_TRUE(rows.row(0).getString("ran_at").find('-') != std::string::npos);

        // ---- status ----
        const std::vector<nova::MigrationStatus> st = m.status();
        NOVA_CHECK_EQ(st.size(), 3u);
        NOVA_CHECK_STR_EQ(st[0].name, "001_create_users");
        NOVA_CHECK_TRUE(st[0].applied);
        NOVA_CHECK_EQ(st[0].batch, 1);
        NOVA_CHECK_FALSE(st[0].ranAt.empty());
        NOVA_CHECK_TRUE(st[2].applied);
        NOVA_CHECK_STR_EQ(st[2].name, "003_create_logs");

        const std::vector<std::string> applied = m.appliedNames();
        NOVA_CHECK_EQ(applied.size(), 3u);
        NOVA_CHECK_STR_EQ(applied[0], "001_create_users");
        NOVA_CHECK_TRUE(m.pendingNames().empty());

        // ---- data bhi wahi ----
        db.query("INSERT INTO users (name, email) VALUES (?, ?)", {"Ram", "ram@example.com"});
        NOVA_CHECK_EQ(db.query("SELECT age FROM users WHERE id = 1").row(0).getInt("age"), 0);
        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM users").row(0).getInt("c"), 1);

        // ---- rollback: aakhri batch (teeno), reverse order ----
        NOVA_CHECK_EQ(m.rollback(), 3);
        NOVA_CHECK_FALSE(nova::Schema::hasTable(db, "users"));
        NOVA_CHECK_FALSE(nova::Schema::hasTable(db, "logs"));
        NOVA_CHECK_EQ(m.appliedCount(), 0u);
        NOVA_CHECK_EQ(m.pendingCount(), 3u);
        NOVA_CHECK_EQ(m.lastBatch(), 0);
        NOVA_CHECK_EQ(m.batchCount(), 0);
        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM migrations").row(0).getInt("c"), 0);

        // ---- khaali batch ka rollback = no-op ----
        NOVA_CHECK_EQ(m.rollback(), 0);
        NOVA_CHECK_EQ(m.rollback(), 0);

        // ---- phir migrate, aur is baar batch 1 hi (table khaali hai) ----
        NOVA_CHECK_EQ(m.migrate(), 3);
        NOVA_CHECK_EQ(m.lastBatch(), 1);
        NOVA_CHECK_TRUE(nova::Schema::hasTable(db, "users"));

        // ---- reset: sab rollback ----
        NOVA_CHECK_EQ(m.reset(), 3);
        NOVA_CHECK_EQ(m.appliedCount(), 0u);
        NOVA_CHECK_FALSE(nova::Schema::hasTable(db, "users"));
        NOVA_CHECK_EQ(m.reset(), 0);              // ab kuch nahi
    }

    // ============================================================
    //  3. batches: naya migration baad me -> batch 2
    // ============================================================
    {
        nova::Connection db;
        db.open(":memory:");
        nova::Migrator m(db);

        m.add("001_create_items",
              [](nova::Connection& c) {
                  nova::Schema::create(c, "items", [](nova::Table& t) {
                      t.increments();
                      t.string("title");
                  });
              },
              [](nova::Connection& c) { nova::Schema::dropIfExists(c, "items"); });

        NOVA_CHECK_EQ(m.migrate(), 1);
        NOVA_CHECK_EQ(m.lastBatch(), 1);

        m.add("002_add_price_to_items",
              [](nova::Connection& c) {
                  nova::Schema::table(c, "items", [](nova::Table& t) {
                      t.decimal("price", 8, 2).defaultTo(0.0);
                  });
              },
              [](nova::Connection& c) {
                  nova::Schema::table(c, "items", [](nova::Table& t) { t.dropColumn("price"); });
              });

        NOVA_CHECK_EQ(m.pendingCount(), 1u);
        NOVA_CHECK_EQ(m.appliedCount(), 1u);
        NOVA_CHECK_EQ(m.pendingNames().size(), 1u);
        NOVA_CHECK_STR_EQ(m.pendingNames()[0], "002_add_price_to_items");

        NOVA_CHECK_EQ(m.migrate(), 1);            // sirf naya chala
        NOVA_CHECK_EQ(m.lastBatch(), 2);
        NOVA_CHECK_EQ(m.batchCount(), 2);
        NOVA_CHECK_EQ(m.appliedCount(), 2u);
        NOVA_CHECK_EQ(m.pendingCount(), 0u);
        NOVA_CHECK_TRUE(nova::Schema::hasColumn(db, "items", "price"));

        const std::vector<nova::MigrationStatus> st = m.status();
        NOVA_CHECK_EQ(st.size(), 2u);
        NOVA_CHECK_EQ(st[0].batch, 1);
        NOVA_CHECK_EQ(st[1].batch, 2);
        NOVA_CHECK_TRUE(st[1].applied);

        // ---- rollback sirf batch 2 ----
        NOVA_CHECK_EQ(m.rollback(), 1);
        NOVA_CHECK_TRUE(nova::Schema::hasTable(db, "items"));
        NOVA_CHECK_FALSE(nova::Schema::hasColumn(db, "items", "price"));
        NOVA_CHECK_EQ(m.appliedCount(), 1u);
        NOVA_CHECK_EQ(m.lastBatch(), 1);
        NOVA_CHECK_EQ(m.batchCount(), 1);
        NOVA_CHECK_TRUE(m.isApplied("001_create_items"));
        NOVA_CHECK_FALSE(m.isApplied("002_add_price_to_items"));

        // ---- reset baaki batch ----
        NOVA_CHECK_EQ(m.reset(), 1);
        NOVA_CHECK_FALSE(nova::Schema::hasTable(db, "items"));
        NOVA_CHECK_EQ(m.appliedCount(), 0u);
    }

    // ============================================================
    //  4. up() throw -> migration record nahi hoti, DDL wapas
    // ============================================================
    {
        nova::Connection db;
        db.open(":memory:");
        nova::Migrator m(db);

        m.add("001_ok",
              [](nova::Connection& c) {
                  nova::Schema::create(c, "good", [](nova::Table& t) {
                      t.increments();
                      t.string("name");
                  });
              },
              [](nova::Connection& c) { nova::Schema::dropIfExists(c, "good"); });

        m.add("002_boom",
              [](nova::Connection& c) {
                  nova::Schema::create(c, "half", [](nova::Table& t) {
                      t.increments();
                      t.string("name");
                  });
                  throw nova::DbError("boom — beech me hi fail");
              },
              [](nova::Connection& c) { nova::Schema::dropIfExists(c, "half"); });

        m.add("003_after",
              [](nova::Connection& c) {
                  nova::Schema::create(c, "later", [](nova::Table& t) { t.increments(); });
              },
              [](nova::Connection& c) { nova::Schema::dropIfExists(c, "later"); });

        NOVA_CHECK_THROWS(m.migrate());
        // 001 chal gaya (record bhi), 002 fail (record nahi, table bhi nahi), 003 abhi nahi
        NOVA_CHECK_TRUE(nova::Schema::hasTable(db, "good"));
        NOVA_CHECK_FALSE(nova::Schema::hasTable(db, "half"));
        NOVA_CHECK_FALSE(nova::Schema::hasTable(db, "later"));
        NOVA_CHECK_TRUE(m.isApplied("001_ok"));
        NOVA_CHECK_FALSE(m.isApplied("002_boom"));
        NOVA_CHECK_FALSE(m.isApplied("003_after"));
        NOVA_CHECK_EQ(m.appliedCount(), 1u);
        NOVA_CHECK_EQ(m.pendingCount(), 2u);
        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM migrations").row(0).getInt("c"), 1);

        // ---- down() bhi throw kar sakta hai: applied hi rehta hai ----
        nova::Migrator badDown(db, "migrations2");
        badDown.add("x",
                    [](nova::Connection& c) {
                        nova::Schema::create(c, "t1", [](nova::Table& t) { t.increments(); });
                    },
                    [](nova::Connection&) { throw nova::DbError("down fail"); });
        NOVA_CHECK_EQ(badDown.migrate(), 1);
        NOVA_CHECK_THROWS(badDown.rollback());
        NOVA_CHECK_TRUE(badDown.isApplied("x"));
        NOVA_CHECK_TRUE(nova::Schema::hasTable(db, "t1"));
    }

    // ============================================================
    //  5. registration ke errors + apna table naam
    // ============================================================
    {
        nova::Connection db;
        db.open(":memory:");
        nova::Migrator m(db, "my_migrations");
        NOVA_CHECK_STR_EQ(m.tableName(), "my_migrations");

        m.add("001_a", [](nova::Connection& c) {
            nova::Schema::create(c, "a", [](nova::Table& t) { t.increments(); });
        });
        NOVA_CHECK_THROWS(m.add("001_a", [](nova::Connection&) {}));       // duplicate naam
        NOVA_CHECK_THROWS(m.add("", [](nova::Connection&) {}));            // khaali naam
        NOVA_CHECK_THROWS(m.add(nullptr));                                 // null
        NOVA_CHECK_THROWS(nova::Migrator(db, "bad name"));                 // galat table naam

        NOVA_CHECK_EQ(m.migrate(), 1);
        NOVA_CHECK_TRUE(nova::Schema::hasTable(db, "my_migrations"));
        NOVA_CHECK_FALSE(nova::Schema::hasTable(db, "migrations"));
        NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM my_migrations").row(0).getInt("c"), 1);
        NOVA_CHECK_EQ(m.appliedCount(), 1u);

        // ---- down diye bina rollback -> clear DbError ----
        NOVA_CHECK_THROWS(m.rollback());
        NOVA_CHECK_TRUE(m.isApplied("001_a"));
    }

    // ============================================================
    //  6. file database par bhi (temp path, koi fixed path nahi)
    // ============================================================
    {
        const std::string path = nova::TempFile::uniquePath("nova_mig") + ".db";
        nova::Connection db;
        db.open(path);

        nova::Migrator m(db);
        m.add("001_create_posts",
              [](nova::Connection& c) {
                  nova::Schema::create(c, "posts", [](nova::Table& t) {
                      t.increments();
                      t.string("title", 120);
                      t.text("body").nullable();
                  });
              },
              [](nova::Connection& c) { nova::Schema::dropIfExists(c, "posts"); });

        NOVA_CHECK_EQ(m.migrate(), 1);
        NOVA_CHECK_EQ(m.migrate(), 0);
        db.close();

        nova::Connection again;
        again.open(path);
        nova::Migrator m2(again);
        m2.add("001_create_posts",
               [](nova::Connection& c) { nova::Schema::create(c, "posts", [](nova::Table& t) { t.increments(); }); },
               [](nova::Connection& c) { nova::Schema::dropIfExists(c, "posts"); });
        NOVA_CHECK_TRUE(m2.isApplied("001_create_posts"));   // disk par yaad hai
        NOVA_CHECK_EQ(m2.pendingCount(), 0u);
        NOVA_CHECK_EQ(m2.migrate(), 0);
        NOVA_CHECK_TRUE(nova::Schema::hasTable(again, "posts"));
        NOVA_CHECK_EQ(m2.rollback(), 1);
        NOVA_CHECK_FALSE(nova::Schema::hasTable(again, "posts"));
        again.close();
        std::remove(path.c_str());
    }
}
NOVA_TEST_END()
