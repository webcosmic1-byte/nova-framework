#pragma once

// ============================================================
//  nova::Seeder + nova::SeederRunner — DB ko shuruaati data se bharna
//
//      nova::SeederRunner seeders(db);                  // connection optional
//
//      seeders.add("roles", [](nova::Connection& db) {
//          db.table("roles").insert(nova::QueryRow{{"name", "admin"}});
//      });
//
//      // ya apni class (run() override)
//      class RoleSeeder : public nova::Seeder {
//      public:
//          RoleSeeder() : Seeder("roles") {}
//          void run(nova::Connection& db) override { ... }
//      };
//      seeders.add(std::make_unique<RoleSeeder>());
//
//      seeders.run();                    // registration order me sab
//      seeders.run("roles");             // sirf ek
//      seeders.list();  seeders.count();  seeders.ran();
//
//      // ek seeder ke andar doosra (nested) — loop se bachne ka check hai
//      seeders.add("users", [&seeders](nova::Connection& db) {
//          seeders.call("roles", db);
//      });
//
//  Laravel ki tarah koi version table nahi — seeder idempotent hona chahiye
//  (pehle `if (count() == 0)` check karo, ya factory + fresh table use karo).
//
//  Koi seeder throw kare to `nova::SeederError` aata hai jisme fail hue seeder
//  ka naam hota hai (nested ho to sabse andar wale ka), aur uske baad ke
//  seeders nahi chalte.
// ============================================================

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <nova/Database/Connection.hpp>
#include <nova/Database/DbError.hpp>

namespace nova {

// Seeder fail hone par — DbError hi hai, bas alag type taaki runner pehchane
class SeederError : public DbError {
public:
    SeederError(const std::string& seeder, const std::string& message)
        : DbError("seeder '" + seeder + "' fail hua: " + message, 0, ""), seeder_(seeder)
    {
    }

    const std::string& seeder() const noexcept { return seeder_; }

private:
    std::string seeder_;
};

// ------------------------------------------------------------
//  Seeder — naam + run(Connection&)
//  Ya to `onRun` se lambda do, ya subclass bana ke `run()` override karo.
// ------------------------------------------------------------
class Seeder {
public:
    using Fn = std::function<void(Connection&)>;

    Seeder() = default;
    explicit Seeder(std::string name) : name_(std::move(name)) {}
    Seeder(std::string name, Fn fn) : name_(std::move(name)), fn_(std::move(fn)) {}
    virtual ~Seeder() = default;

    const std::string& name() const { return name_; }
    Seeder& name(std::string value)
    {
        name_ = std::move(value);
        return *this;
    }

    Seeder& onRun(Fn fn)
    {
        fn_ = std::move(fn);
        return *this;
    }
    bool hasCallback() const { return static_cast<bool>(fn_); }

    // Default: `onRun` wala callback chalao. Kuch set nahi hai to DbError.
    virtual void run(Connection& conn);

protected:
    std::string name_;
    Fn fn_;
};

// ------------------------------------------------------------
//  SeederRunner — register karo, order me chalao
// ------------------------------------------------------------
class SeederRunner {
public:
    using NestedFn = std::function<void(Connection&, SeederRunner&)>;

    SeederRunner() = default;
    explicit SeederRunner(Connection& conn) : conn_(&conn) {}

    SeederRunner(const SeederRunner&) = delete;
    SeederRunner& operator=(const SeederRunner&) = delete;

    // default connection (run() / run(name) isko use karte hain)
    SeederRunner& connection(Connection& conn)
    {
        conn_ = &conn;
        return *this;
    }
    Connection* connection() const { return conn_; }

    // ---- register ----
    SeederRunner& add(Seeder seeder);
    SeederRunner& add(const std::string& name, Seeder::Fn fn);
    SeederRunner& add(const std::string& name, NestedFn fn);   // runner bhi milta hai
    SeederRunner& add(std::unique_ptr<Seeder> seeder);
    SeederRunner& addShared(std::shared_ptr<Seeder> seeder);

    // ---- dekho ----
    std::vector<std::string> list() const;
    std::size_t count() const { return seeders_.size(); }
    bool has(const std::string& name) const;
    std::size_t indexOf(const std::string& name) const;   // npos = nahi hai

    // ---- chalao ----
    void run();                                              // sab, registration order
    void run(Connection& conn);                              // sab, is connection par
    void run(const std::string& name);                       // ek
    void run(const std::string& name, Connection& conn);     // ek, is connection par
    // nested call (seeder ke andar se) — apne aap ko call karne par SeederError
    void call(const std::string& name, Connection& conn);
    void call(const std::string& name);

    // ---- natija ----
    const std::vector<std::string>& ran() const { return ran_; }
    const std::string& failedName() const { return failedName_; }
    void clear();
    void clearResult()
    {
        ran_.clear();
        failedName_.clear();
    }

private:
    void runOne(const std::string& name, Connection& conn);
    void requireConnection() const;

    std::vector<std::unique_ptr<Seeder>> seeders_;
    Connection* conn_ = nullptr;
    std::vector<std::string> stack_;   // nested call ka stack (loop check)
    std::vector<std::string> ran_;
    std::string failedName_;
};

} // namespace nova
