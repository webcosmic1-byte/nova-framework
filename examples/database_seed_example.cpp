// ============================================================
//  database_seed_example.cpp — nova::Faker + nova::Factory + nova::Seeder
//
//  Chalane ka tarika:
//      cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON
//      cmake --build build --target example_database_seed_example
//      ./build/example_database_seed_example
//
//  Kya dikhta hai:
//    1. Faker — seedable fake data (word/name/email/phone/date/uuid)
//    2. Factory — table ka blueprint, define/state/sequence, make()/create()
//    3. SeederRunner — roles/users/notes seeders, registration order,
//       nested call(), aur ek failing seeder ka error (naam ke saath)
// ============================================================

#include <nova/Database.hpp>

#include <iostream>
#include <string>
#include <vector>

namespace {

// apni class wala seeder — run() override
class RoleSeeder : public nova::Seeder {
public:
    RoleSeeder() : Seeder("roles") {}

    void run(nova::Connection& db) override
    {
        // idempotent: pehle se bhara hai to kuch mat karo (nested call se
        // dobara aane par UNIQUE constraint nahi tootega)
        if (db.table("roles").count() != 0) {
            return;
        }
        for (const char* name : {"admin", "editor", "user"}) {
            db.table("roles").insert(nova::QueryRow{{"name", name}});
        }
    }
};

}  // namespace

int main()
{
    std::cout << "===== 1. nova::Faker (seed = 42) =====\n";
    nova::Faker faker(42);
    std::cout << "word      : " << faker.word() << "\n";
    std::cout << "sentence  : " << faker.sentence(5) << "\n";
    std::cout << "name      : " << faker.name() << "\n";
    std::cout << "email     : " << faker.email() << "\n";
    std::cout << "phone     : " << faker.phone() << "\n";
    std::cout << "integer   : " << faker.integer(18, 60) << "\n";
    std::cout << "decimal   : " << faker.decimal(10.0, 20.0, 2) << "\n";
    std::cout << "boolean   : " << (faker.boolean() ? "true" : "false") << "\n";
    std::cout << "date      : " << faker.date(30) << "\n";
    std::cout << "dateTime  : " << faker.dateTime(30) << "\n";
    std::cout << "uuid      : " << faker.uuid() << "\n";

    // wahi seed -> wahi sequence
    nova::Faker again(42);
    std::cout << "seed 42 dobara -> word: " << again.word() << "  (pehle jaisa hi)\n\n";

    // ---- DB taiyaar karo ----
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
        t.integer("age").defaultTo(18);
        t.string("role").defaultTo("user");
        t.integer("role_id").nullable();
    });
    nova::Schema::create(db, "notes", [](nova::Table& t) {
        t.increments();
        t.string("body", 200);
    });

    // ============================================================
    //  2. nova::Factory
    // ============================================================
    std::cout << "===== 2. nova::Factory =====\n";
    nova::Factory users("users", 7);
    users.define("name", [](nova::Faker& f) { return nova::Value(f.name()); })
            .define("email", [](nova::Faker& f) { return nova::Value(f.email()); })
            .define("age", [](nova::Faker& f) { return nova::Value(f.integer(18, 60)); })
            .count(3);

    const std::vector<nova::QueryRow> rows = users.make();   // DB ke bina
    std::cout << "make() -> " << rows.size() << " rows (abhi insert nahi hui)\n";
    for (const nova::QueryRow& row : rows) {
        for (const auto& item : row) {
            std::cout << "  " << item.first << "=" << item.second.toString();
        }
        std::cout << "\n";
    }

    // named state + override
    users.state("admin", nova::QueryRow{{"role", "admin"}});
    users.useState("admin");
    users.override("age", 50);
    const nova::QueryRow admin = users.createOne(db);
    std::cout << "state admin + override age ->";
    for (const auto& item : admin) {
        if (item.first == "role" || item.first == "age" || item.first == "id") {
            std::cout << " " << item.first << "=" << item.second.toString();
        }
    }
    std::cout << "  (role state se, age override se, id DB se)\n";

    // sequence column
    nova::Factory emp("users", 9);
    emp.define("name", [](nova::Faker& f) { return nova::Value(f.name()); })
            .define("email", [](nova::Faker& f) { return nova::Value(f.email()); })
            .sequence("age", 20, 5)
            .count(3);
    for (const nova::QueryRow& row : emp.make()) {
        for (const auto& item : row) {
            std::cout << "  " << item.first << "=" << item.second.toString();
        }
        std::cout << "\n";
    }

    // create() -> asli INSERT + id wapas
    nova::Factory bulk("users", 21);
    bulk.define("name", [](nova::Faker& f) { return nova::Value(f.name()); })
            .define("email", [](nova::Faker& f) { return nova::Value(f.email()); })
            .count(2);
    const std::vector<nova::QueryRow> created = bulk.create(db);
    std::cout << "create() -> " << created.size() << " rows, ids: ";
    for (const nova::QueryRow& row : created) {
        for (const auto& item : row) {
            if (item.first == "id") {
                std::cout << item.second.toInt() << " ";
            }
        }
    }
    std::cout << "\n";
    std::cout << "users table me total rows: " << db.table("users").count() << "\n\n";

    // ============================================================
    //  3. nova::SeederRunner
    // ============================================================
    std::cout << "===== 3. nova::SeederRunner =====\n";
    nova::SeederRunner seeders(db);
    seeders.add(std::make_unique<RoleSeeder>());        // class seeder
    seeders.add("users", [&seeders](nova::Connection& conn) {
        seeders.call("roles", conn);                    // nested call
        const long long roleId = conn.table("roles").where("name", "admin").first().row(0).getInt("id");
        nova::Factory factory("users", 5);
        factory.define("name", [](nova::Faker& f) { return nova::Value(f.name()); })
                .define("email", [](nova::Faker& f) { return nova::Value(f.email()); })
                .override("role", "admin")
                .override("role_id", roleId)
                .count(2)
                .create(conn);
    });
    seeders.add("notes", [](nova::Connection& conn) {
        conn.table("notes").insert(nova::QueryRow{{"body", "pehla note"}});
    });

    std::cout << "registered (" << seeders.count() << "): ";
    for (const std::string& name : seeders.list()) {
        std::cout << name << " ";
    }
    std::cout << "\n";

    seeders.run();   // registration order me sab
    std::cout << "ran: ";
    for (const std::string& name : seeders.ran()) {
        std::cout << name << " ";
    }
    std::cout << "\n";
    std::cout << "roles rows : " << db.table("roles").count() << "\n";
    std::cout << "users rows : " << db.table("users").count() << "\n";
    std::cout << "notes rows : " << db.table("notes").count() << "\n\n";

    // ---- ek failing seeder: naam ke saath error, aage kuch nahi chalta ----
    nova::SeederRunner broken(db);
    broken.add("ok", [](nova::Connection& conn) {
        conn.table("notes").insert(nova::QueryRow{{"body", "theek hai"}});
    });
    broken.add("kharab", [](nova::Connection&) { throw std::runtime_error("data hi galat hai"); });
    broken.add("kabhi_nahi", [](nova::Connection& conn) {
        conn.table("notes").insert(nova::QueryRow{{"body", "ye nahi chalega"}});
    });
    try {
        broken.run();
    } catch (const nova::SeederError& error) {
        std::cout << "SeederError -> seeder: " << error.seeder() << "\n";
        std::cout << "  what: " << error.what() << "\n";
        std::cout << "  failedName: " << broken.failedName() << "\n";
        std::cout << "  'kabhi_nahi' chala? " << (broken.ran().size() == 2 ? "haan" : "nahi") << "\n";
    }
    std::cout << "\nSab theek. DB band.\n";
    db.close();
    return 0;
}
