// ============================================================
//  database_migration_example.cpp — Schema builder + Migrations
//
//  Build:  cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//          cmake --build build --target example_database_migration_example
//  Run:    ./build/example_database_migration_example
//
//  Dikhaata hai:
//    1) Schema::create / table (alter) / hasTable / hasColumn / rename / drop
//    2) Table blueprint ke column types + modifiers (nullable/default/unique/
//       index/primary/autoincrement/references)
//    3) Migrator: add(), migrate(), status(), rollback(), reset()
//    4) up() throw -> migration record nahi hoti, DDL wapas roll ho jaati hai
// ============================================================

#include <nova/Database.hpp>

#include <iostream>
#include <string>
#include <vector>

namespace {

void printStatus(const char* title, const nova::Migrator& m)
{
    std::cout << title << "  (applied " << m.appliedCount() << ", pending " << m.pendingCount()
              << ", batch " << m.lastBatch() << ")\n";
    for (const nova::MigrationStatus& s : m.status()) {
        std::cout << "  " << (s.applied ? "[x] " : "[ ] ") << s.name;
        if (s.applied) {
            std::cout << "  batch=" << s.batch << "  ran_at=" << s.ranAt;
        }
        std::cout << "\n";
    }
}

} // namespace

int main()
{
    nova::Connection db;
    db.open(":memory:");

    // ------------------------------------------------------------
    //  1. Schema builder — seedha use
    // ------------------------------------------------------------
    nova::Schema::create(db, "teams", [](nova::Table& t) {
        t.increments();                              // id INTEGER PRIMARY KEY AUTOINCREMENT
        t.string("title", 60).unique();
        t.string("slug", 60).index();
        t.timestamp("created_at").nullable();
    });

    nova::Schema::create(db, "users", [](nova::Table& t) {
        t.increments();
        t.string("name", 100).nullable(false);
        t.string("email").unique();
        t.integer("age").defaultTo(18);
        t.boolean("active").defaultTo(true);
        t.decimal("balance", 10, 2).defaultTo(0.0);
        t.text("bio").nullable();
        t.json("meta").nullable();
        t.blob("avatar").nullable();
        t.integer("team_id").nullable();
        t.foreign("team_id", "teams");               // REFERENCES "teams"("id")
    });

    std::cout << "hasTable(users) = " << nova::Schema::hasTable(db, "users")
              << ", hasColumn(users.age) = " << nova::Schema::hasColumn(db, "users", "age")
              << ", columns = " << nova::Schema::columns(db, "users").size() << "\n";

    // SQL bina chalaye dekho
    nova::Table blueprint("notes");
    blueprint.increments();
    blueprint.string("body");
    blueprint.boolean("pinned").defaultTo(false);
    std::cout << "\n-- generated SQL --\n" << blueprint.toSql() << "\n\n";

    // ------------------------------------------------------------
    //  2. ALTER TABLE (SQLite jitna allow karta hai)
    // ------------------------------------------------------------
    nova::Schema::table(db, "users", [](nova::Table& t) {
        t.string("nickname", 40).nullable();
        t.integer("points").defaultTo(0);
        t.string("code", 20).unique();               // CREATE UNIQUE INDEX se aata hai
        t.renameColumn("nickname", "handle");
        t.dropColumn("bio");
    });
    std::cout << "after alter: handle=" << nova::Schema::hasColumn(db, "users", "handle")
              << " bio=" << nova::Schema::hasColumn(db, "users", "bio")
              << " points=" << nova::Schema::hasColumn(db, "users", "points") << "\n\n";

    // ------------------------------------------------------------
    //  3. Migrations
    // ------------------------------------------------------------
    // upar ke demo tables hata do, taaki migrations saaf DB par chalein
    nova::Schema::dropIfExists(db, "users");
    nova::Schema::dropIfExists(db, "teams");

    nova::Migrator m(db);                            // version table: "migrations"

    m.add("001_create_users",
          [](nova::Connection& c) {
              nova::Schema::create(c, "users", [](nova::Table& t) {
                  t.increments();
                  t.string("name", 100);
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

    m.add("003_create_posts",
          [](nova::Connection& c) {
              nova::Schema::create(c, "posts", [](nova::Table& t) {
                  t.increments();
                  t.integer("user_id").index();
                  t.string("title", 120);
                  t.text("body").nullable();
              });
          },
          [](nova::Connection& c) { nova::Schema::dropIfExists(c, "posts"); });

    printStatus("before migrate:", m);
    std::cout << "migrate() -> " << m.migrate() << " migration(s) chali\n";
    std::cout << "migrate() dobara -> " << m.migrate() << " (kuch pending nahi)\n";
    printStatus("after migrate:", m);

    // data daalo, phir rollback me table gayab dekho
    db.query("INSERT INTO users (name, email, age) VALUES (?, ?, ?)", {"Ram", "ram@example.com", 30});
    std::cout << "\nusers rows = " << db.query("SELECT COUNT(*) AS c FROM users").row(0).getInt("c")
              << ", version table rows = "
              << db.query("SELECT COUNT(*) AS c FROM migrations").row(0).getInt("c") << "\n";

    std::cout << "rollback() -> " << m.rollback() << " (poora batch, reverse order)\n";
    std::cout << "hasTable(users) = " << nova::Schema::hasTable(db, "users")
              << ", hasTable(posts) = " << nova::Schema::hasTable(db, "posts") << "\n";
    std::cout << "rollback() dobara -> " << m.rollback() << " (khaali batch = no-op)\n\n";

    // ------------------------------------------------------------
    //  4. up() throw -> record nahi, DDL wapas
    // ------------------------------------------------------------
    nova::Migrator broken(db, "broken_migrations");
    broken.add("001_good",
               [](nova::Connection& c) {
                   nova::Schema::create(c, "ok_table", [](nova::Table& t) { t.increments(); });
               },
               [](nova::Connection& c) { nova::Schema::dropIfExists(c, "ok_table"); });
    broken.add("002_bad",
               [](nova::Connection& c) {
                   nova::Schema::create(c, "half_table", [](nova::Table& t) { t.increments(); });
                   throw nova::DbError("boom — migration beech me fail");
               },
               [](nova::Connection& c) { nova::Schema::dropIfExists(c, "half_table"); });

    try {
        broken.migrate();
    } catch (const nova::DbError& e) {
        std::cout << "caught: " << e.what() << "\n";
    }
    std::cout << "001_good applied = " << broken.isApplied("001_good")
              << ", 002_bad applied = " << broken.isApplied("002_bad") << "\n";
    std::cout << "ok_table = " << nova::Schema::hasTable(db, "ok_table")
              << ", half_table (rollback ho gaya) = " << nova::Schema::hasTable(db, "half_table")
              << "\n";
    std::cout << "reset() -> " << broken.reset() << "\n";

    // ------------------------------------------------------------
    //  5. rename + drop
    // ------------------------------------------------------------
    nova::Schema::create(db, "legacy", [](nova::Table& t) {
        t.increments();
        t.string("note").nullable();
    });
    nova::Schema::rename(db, "legacy", "squads");
    std::cout << "\nafter rename: legacy=" << nova::Schema::hasTable(db, "legacy")
              << " squads=" << nova::Schema::hasTable(db, "squads") << "\n";
    nova::Schema::dropIfExists(db, "squads");
    std::cout << "tables now:";
    for (const std::string& name : nova::Schema::tables(db)) {
        std::cout << " " << name;
    }
    std::cout << "\n";

    return 0;
}
