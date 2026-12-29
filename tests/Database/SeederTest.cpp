// ============================================================
//  SeederTest — nova::Seeder + nova::SeederRunner
//
//  :memory: sqlite DB par asli seeding: Schema::create se table, phir
//  seeders se rows, aur SELECT se assert. Registration order, run(name),
//  list/count/has/indexOf, nested call() (loop bhi), throw -> SeederError
//  me fail hue seeder ka naam, subclass seeder, shared_ptr seeder,
//  default connection, clear/clearResult.
// ============================================================

#include <nova/Database.hpp>
#include <nova/Test.hpp>

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

nova::Connection makeDb()
{
    nova::Connection db;
    db.open(":memory:");
    nova::Schema::create(db, "roles", [](nova::Table& t) {
        t.increments();
        t.string("name", 50).unique();
    });
    nova::Schema::create(db, "users", [](nova::Table& t) {
        t.increments();
        t.string("name", 100);
        t.string("email", 150);
        t.integer("role_id").nullable();
    });
    nova::Schema::create(db, "notes", [](nova::Table& t) {
        t.increments();
        t.string("body", 200);
    });
    return db;
}

// apni class wala seeder — run() override
class RoleSeeder : public nova::Seeder {
public:
    RoleSeeder() : Seeder("roles") {}

    void run(nova::Connection& db) override
    {
        for (const char* name : {"admin", "editor", "user"}) {
            db.table("roles").insert(nova::QueryRow{{"name", name}});
        }
    }
};

// shared_ptr seeder (lambda ke saath)
std::shared_ptr<nova::Seeder> noteSeeder()
{
    return std::make_shared<nova::Seeder>(
            "notes", [](nova::Connection& db) {
                db.table("notes").insert(nova::QueryRow{{"body", "pehla note"}});
            });
}

}  // namespace

NOVA_TEST_MAIN("nova::Seeder (register / run / order / nested / errors)")
{
    nova::Connection db = makeDb();

    // ---------- khaali runner ----------
    nova::SeederRunner runner;
    NOVA_CHECK_EQ(runner.count(), static_cast<std::size_t>(0));
    NOVA_CHECK_TRUE(runner.list().empty());
    NOVA_CHECK_FALSE(runner.has("roles"));
    NOVA_CHECK_TRUE(runner.connection() == nullptr);
    NOVA_CHECK_TRUE(runner.ran().empty());
    NOVA_CHECK_STR_EQ(runner.failedName(), "");
    NOVA_CHECK_EQ(runner.indexOf("roles"), std::string::npos);

    // connection set nahi -> run() par saaf error
    bool noConn = false;
    try {
        runner.run();
    } catch (const nova::DbError&) {
        noConn = true;
    }
    NOVA_CHECK_TRUE(noConn);
    NOVA_CHECK_TRUE(runner.connection() == nullptr);

    // ---------- register: lambda / class / shared_ptr ----------
    nova::SeederRunner seeders(db);
    NOVA_CHECK_TRUE(seeders.connection() == &db);

    seeders.add("roles", [](nova::Connection& conn) {
        for (const char* name : {"admin", "editor", "user"}) {
            conn.table("roles").insert(nova::QueryRow{{"name", name}});
        }
    });
    seeders.add("users", [](nova::Connection& conn) {
        const long long adminId = conn.table("roles").where("name", "admin").first().row(0).getInt("id");
        conn.table("users").insert(nova::QueryRow{{"name", "Ram"}, {"email", "ram@example.com"}, {"role_id", adminId}});
        conn.table("users").insert(nova::QueryRow{{"name", "Sita"}, {"email", "sita@example.com"}, {"role_id", adminId}});
    });
    NOVA_CHECK_EQ(seeders.count(), static_cast<std::size_t>(2));
    NOVA_CHECK_TRUE(seeders.has("roles"));
    NOVA_CHECK_TRUE(seeders.has("users"));
    NOVA_CHECK_FALSE(seeders.has("notes"));
    NOVA_CHECK_EQ(seeders.indexOf("roles"), static_cast<std::size_t>(0));
    NOVA_CHECK_EQ(seeders.indexOf("users"), static_cast<std::size_t>(1));
    NOVA_CHECK_EQ(seeders.indexOf("notes"), std::string::npos);

    const std::vector<std::string> names = seeders.list();
    NOVA_CHECK_EQ(names.size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(names[0], "roles");
    NOVA_CHECK_STR_EQ(names[1], "users");

    // abhi kuch nahi chala
    NOVA_CHECK_EQ(db.table("roles").count(), 0LL);
    NOVA_CHECK_EQ(db.table("users").count(), 0LL);

    // ---------- run(): registration order me sab ----------
    seeders.run();
    NOVA_CHECK_EQ(db.table("roles").count(), 3LL);
    NOVA_CHECK_EQ(db.table("users").count(), 2LL);
    NOVA_CHECK_EQ(seeders.ran().size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(seeders.ran()[0], "roles");
    NOVA_CHECK_STR_EQ(seeders.ran()[1], "users");
    NOVA_CHECK_STR_EQ(seeders.failedName(), "");

    const nova::ResultSet roles = db.table("roles").orderBy("id").get();
    NOVA_CHECK_STR_EQ(roles.row(0).getString("name"), "admin");
    NOVA_CHECK_STR_EQ(roles.row(1).getString("name"), "editor");
    NOVA_CHECK_STR_EQ(roles.row(2).getString("name"), "user");
    NOVA_CHECK_EQ(roles.row(0).getInt("id"), 1LL);

    const nova::ResultSet users = db.table("users").orderBy("id").get();
    NOVA_CHECK_STR_EQ(users.row(0).getString("name"), "Ram");
    NOVA_CHECK_STR_EQ(users.row(1).getString("email"), "sita@example.com");
    NOVA_CHECK_EQ(users.row(0).getInt("role_id"), 1LL);   // admin ka id

    // ---------- run(name): sirf ek ----------
    nova::Connection db2 = makeDb();
    nova::SeederRunner seeders2(db2);
    seeders2.add("roles", [](nova::Connection& conn) {
        conn.table("roles").insert(nova::QueryRow{{"name", "admin"}});
    });
    seeders2.add("notes", [](nova::Connection& conn) {
        conn.table("notes").insert(nova::QueryRow{{"body", "hello"}});
    });
    seeders2.run("notes");
    NOVA_CHECK_EQ(db2.table("notes").count(), 1LL);
    NOVA_CHECK_EQ(db2.table("roles").count(), 0LL);
    NOVA_CHECK_EQ(seeders2.ran().size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(seeders2.ran()[0], "notes");

    // explicit connection wala run(name, conn)
    nova::Connection db3 = makeDb();
    seeders2.run("roles", db3);
    NOVA_CHECK_EQ(db3.table("roles").count(), 1LL);
    NOVA_CHECK_EQ(db2.table("roles").count(), 0LL);
    // ran() dono runs ka record rakhta hai (clearResult() se saaf hota hai)
    NOVA_CHECK_EQ(seeders2.ran().size(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(seeders2.ran()[0], "notes");
    NOVA_CHECK_STR_EQ(seeders2.ran()[1], "roles");

    // run(conn): sab, us connection par (naya DB -> unique constraint theek)
    nova::Connection db3b = makeDb();
    seeders2.run(db3b);
    NOVA_CHECK_EQ(db3b.table("roles").count(), 1LL);
    NOVA_CHECK_EQ(db3b.table("notes").count(), 1LL);
    NOVA_CHECK_EQ(seeders2.ran().size(), static_cast<std::size_t>(2));

    // ---------- nested call() ----------
    nova::Connection db4 = makeDb();
    nova::SeederRunner nested(db4);
    nested.add("roles", [](nova::Connection& conn) {
        conn.table("roles").insert(nova::QueryRow{{"name", "admin"}});
    });
    nested.add("users", [&nested](nova::Connection& conn) {
        nested.call("roles", conn);   // pehle roles
        conn.table("users").insert(nova::QueryRow{{"name", "Ram"}, {"role_id", 1}});
    });
    nested.run("users");
    NOVA_CHECK_EQ(db4.table("roles").count(), 1LL);   // nested se aaya
    NOVA_CHECK_EQ(db4.table("users").count(), 1LL);
    NOVA_CHECK_EQ(db4.table("users").where("role_id", 1LL).count(), 1LL);
    NOVA_CHECK_EQ(nested.ran().size(), static_cast<std::size_t>(2));

    // NestedFn overload — runner khud milta hai
    nova::Connection db5 = makeDb();
    nova::SeederRunner nested2(db5);
    nested2.add("roles", [](nova::Connection& conn) {
        conn.table("roles").insert(nova::QueryRow{{"name", "editor"}});
    });
    nested2.add("users", [](nova::Connection& conn, nova::SeederRunner& self) {
        self.call("roles", conn);
        conn.table("users").insert(nova::QueryRow{{"name", "Sita"}, {"role_id", 1}});
    });
    nested2.run("users");   // andar se roles call hota hai
    NOVA_CHECK_EQ(db5.table("roles").count(), 1LL);
    NOVA_CHECK_EQ(db5.table("users").count(), 1LL);

    // loop -> SeederError, aur usse aage kuch nahi chalta
    nova::Connection db6 = makeDb();
    nova::SeederRunner looper(db6);
    looper.add("a", [&looper](nova::Connection& conn) { looper.call("b", conn); });
    looper.add("b", [&looper](nova::Connection& conn) { looper.call("a", conn); });
    bool loopThrew = false;
    std::string loopName;
    try {
        looper.run("a");
    } catch (const nova::SeederError& error) {
        loopThrew = true;
        loopName = error.seeder();
    }
    NOVA_CHECK_TRUE(loopThrew);
    NOVA_CHECK_STR_EQ(loopName, "a");
    NOVA_CHECK_STR_EQ(looper.failedName(), "a");
    NOVA_CHECK_TRUE(looper.ran().empty());

    // ---------- throw -> naam ke saath, aage nahi ----------
    nova::Connection db7 = makeDb();
    nova::SeederRunner failing(db7);
    failing.add("first", [](nova::Connection& conn) {
        conn.table("roles").insert(nova::QueryRow{{"name", "admin"}});
    });
    failing.add("boom", [](nova::Connection&) { throw std::runtime_error("data kharab hai"); });
    failing.add("third", [](nova::Connection& conn) {
        conn.table("notes").insert(nova::QueryRow{{"body", "kabhi nahi"}});
    });

    bool threw = false;
    std::string failed;
    std::string message;
    try {
        failing.run();
    } catch (const nova::SeederError& error) {
        threw = true;
        failed = error.seeder();
        message = error.what();
    }
    NOVA_CHECK_TRUE(threw);
    NOVA_CHECK_STR_EQ(failed, "boom");
    NOVA_CHECK_STR_EQ(failing.failedName(), "boom");
    NOVA_CHECK_TRUE(message.find("boom") != std::string::npos);
    NOVA_CHECK_TRUE(message.find("data kharab hai") != std::string::npos);
    NOVA_CHECK_EQ(db7.table("roles").count(), 1LL);   // pehla chala
    NOVA_CHECK_EQ(db7.table("notes").count(), 0LL);   // teesra nahi chala
    NOVA_CHECK_EQ(failing.ran().size(), static_cast<std::size_t>(1));
    NOVA_CHECK_STR_EQ(failing.ran()[0], "first");

    // DbError bhi SeederError me convert hota hai (naam ke saath)
    nova::Connection db8 = makeDb();
    nova::SeederRunner dbFail(db8);
    dbFail.add("bad_sql", [](nova::Connection& conn) {
        conn.table("nope").insert(nova::QueryRow{{"x", 1}});
    });
    bool dbFailThrew = false;
    try {
        dbFail.run();
    } catch (const nova::SeederError& error) {
        dbFailThrew = true;
        NOVA_CHECK_STR_EQ(error.seeder(), "bad_sql");
        NOVA_CHECK_TRUE(std::string(error.what()).find("no such table") != std::string::npos);
    }
    NOVA_CHECK_TRUE(dbFailThrew);
    NOVA_CHECK_STR_EQ(dbFail.failedName(), "bad_sql");

    // register na hue seeder ko call karna
    bool unknownThrew = false;
    try {
        failing.run("ghost");
    } catch (const nova::SeederError& error) {
        unknownThrew = true;
        NOVA_CHECK_STR_EQ(error.seeder(), "ghost");
    }
    NOVA_CHECK_TRUE(unknownThrew);
    NOVA_CHECK_STR_EQ(failing.failedName(), "ghost");

    // ---------- subclass seeder + shared_ptr seeder ----------
    nova::Connection db9 = makeDb();
    nova::SeederRunner mixed(db9);
    mixed.add(std::make_unique<RoleSeeder>());
    mixed.addShared(noteSeeder());
    NOVA_CHECK_EQ(mixed.count(), static_cast<std::size_t>(2));
    NOVA_CHECK_STR_EQ(mixed.list()[0], "roles");
    NOVA_CHECK_STR_EQ(mixed.list()[1], "notes");
    mixed.run();
    NOVA_CHECK_EQ(db9.table("roles").count(), 3LL);
    NOVA_CHECK_EQ(db9.table("notes").count(), 1LL);
    NOVA_CHECK_STR_EQ(db9.table("roles").orderBy("id").first().row(0).getString("name"), "admin");
    NOVA_CHECK_STR_EQ(db9.table("notes").first().row(0).getString("body"), "pehla note");

    // ---------- Seeder object alag se ----------
    nova::Seeder bare("bare");
    NOVA_CHECK_STR_EQ(bare.name(), "bare");
    NOVA_CHECK_FALSE(bare.hasCallback());
    bool bareThrew = false;
    try {
        bare.run(db9);
    } catch (const nova::SeederError&) {
        bareThrew = true;
    }
    NOVA_CHECK_TRUE(bareThrew);

    nova::Seeder named("old");
    named.name("new").onRun([](nova::Connection& conn) {
        conn.table("notes").insert(nova::QueryRow{{"body", "seeder object"}});
    });
    NOVA_CHECK_STR_EQ(named.name(), "new");
    NOVA_CHECK_TRUE(named.hasCallback());
    named.run(db9);
    NOVA_CHECK_EQ(db9.table("notes").count(), 2LL);

    // ---------- clear / clearResult ----------
    mixed.clearResult();
    NOVA_CHECK_TRUE(mixed.ran().empty());
    NOVA_CHECK_STR_EQ(mixed.failedName(), "");
    NOVA_CHECK_EQ(mixed.count(), static_cast<std::size_t>(2));   // seeders rehte hain

    mixed.clear();
    NOVA_CHECK_EQ(mixed.count(), static_cast<std::size_t>(0));
    NOVA_CHECK_TRUE(mixed.list().empty());
    NOVA_CHECK_TRUE(mixed.ran().empty());
    NOVA_CHECK_FALSE(mixed.has("roles"));

    // ---------- seeder idempotent (count check) ----------
    nova::Connection db10 = makeDb();
    nova::SeederRunner idem(db10);
    idem.add("roles", [](nova::Connection& conn) {
        if (conn.table("roles").count() != 0) {
            return;   // pehle se bhara hai -> kuch mat karo
        }
        conn.table("roles").insert(nova::QueryRow{{"name", "admin"}});
    });
    idem.run();
    idem.run();
    NOVA_CHECK_EQ(db10.table("roles").count(), 1LL);

    // ---------- nullptr seeder ----------
    bool nullThrew = false;
    try {
        idem.add(std::unique_ptr<nova::Seeder>());
    } catch (const nova::DbError&) {
        nullThrew = true;
    }
    NOVA_CHECK_TRUE(nullThrew);
}
NOVA_TEST_END()
