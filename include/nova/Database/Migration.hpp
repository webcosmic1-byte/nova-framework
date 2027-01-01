#pragma once

// ============================================================
//  nova::Migration + nova::Migrator — migrations (Laravel jaisa)
//
//      #include <nova/Database.hpp>
//
//      nova::Connection db;
//      db.open("app.db");
//
//      nova::Migrator m(db);                       // "migrations" table
//      m.add("001_create_users",
//            [](nova::Connection& c) {
//                nova::Schema::create(c, "users", [](nova::Table& t) {
//                    t.increments();
//                    t.string("name");
//                });
//            },
//            [](nova::Connection& c) { nova::Schema::dropIfExists(c, "users"); });
//
//      m.migrate();      // pending sab chalaye, 1 batch me record
//      m.migrate();      // dobara -> 0 (kuch pending nahi)
//      m.status();       // [{name, applied, batch, ranAt}, ...]
//      m.rollback();     // aakhri batch ka down(), reverse order me
//      m.reset();        // sab rollback
//
//  Ya apni class banao (zada control chahiye to):
//      class CreateUsers : public nova::Migration {
//          std::string name() const override { return "001_create_users"; }
//          void up(nova::Connection& c) override { ... }
//          void down(nova::Connection& c) override { ... }
//      };
//      m.add(std::make_unique<CreateUsers>());
//
//  Version table (default "migrations"):
//      id INTEGER PRIMARY KEY AUTOINCREMENT,
//      migration TEXT NOT NULL UNIQUE,
//      batch     INTEGER NOT NULL,
//      ran_at    TEXT NOT NULL          -- SQLite datetime('now'), UTC
//
//  Har up() / down() apne transaction me chalta hai, PAR ye guarantee sirf
//  SQLite aur PostgreSQL par sach hai (dono me DDL transactional hai):
//  beech me throw hua to sab wapas, aur migration "applied" record nahi hoti.
//  Record bhi usi transaction me jaata hai.
//
//  MySQL par ye guarantee NAHI hai — MySQL har DDL statement se pehle
//  implicit COMMIT kar deta hai, isliye rollback() pichhli DDL wapas nahi
//  laata. Wahan up() beech me fail hone par aadha kaam disk par pada reh
//  sakta hai (table ban gayi, version table me row nahi) aur agla migrate()
//  wahi migration dobara chalayega ("table already exists" mil sakta hai).
//  Isliye MySQL par migration ko idempotent rakho (CREATE TABLE IF NOT EXISTS
//  wagairah) — Migrator::ddlIsTransactional(dialect) se check kar sakte ho,
//  aur MySQL par fail hone par error message me partial-state ki baat likhi
//  aati hai.
// ============================================================

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <nova/Database/Connection.hpp>

namespace nova {

// Migration ka function type
using MigrationFn = std::function<void(Connection&)>;

// ------------------------------------------------------------
//  Migration — base interface
// ------------------------------------------------------------
class Migration {
public:
    virtual ~Migration() = default;
    virtual std::string name() const = 0;
    virtual void up(Connection& conn) = 0;
    virtual void down(Connection& conn) = 0;
};

// ------------------------------------------------------------
//  CallbackMigration — do lambda se migration (sabse aasan)
// ------------------------------------------------------------
class CallbackMigration : public Migration {
public:
    CallbackMigration(std::string name, MigrationFn up, MigrationFn down);
    std::string name() const override { return name_; }
    void up(Connection& conn) override;
    void down(Connection& conn) override;

private:
    std::string name_;
    MigrationFn up_;
    MigrationFn down_;
};

// ------------------------------------------------------------
//  MigrationStatus — status() ka ek row
// ------------------------------------------------------------
struct MigrationStatus {
    std::string name;
    bool applied = false;
    int batch = 0;
    std::string ranAt;
};

// ------------------------------------------------------------
//  Migrator
// ------------------------------------------------------------
class Migrator {
public:
    explicit Migrator(Connection& conn, std::string tableName = "migrations");

    // ---- registration (order hi chalne ka order hai) ----
    Migrator& add(const std::string& name, MigrationFn up, MigrationFn down = nullptr);
    Migrator& add(std::unique_ptr<Migration> migration);
    const std::vector<std::string>& registered() const { return registered_; }
    std::size_t registeredCount() const { return migrations_.size(); }

    // ---- version table ----
    const std::string& tableName() const { return tableName_; }
    std::string repositorySql() const;                 // connection ke dialect ke hisaab se
    void ensureRepository();

    // Bina connection SQL banao (tests / debug)
    static std::string repositorySql(const Dialect& dialect, const std::string& tableName);
    static std::string recordSql(const Dialect& dialect, const std::string& tableName);

    // Is dialect par DDL rollback hota hai ya nahi: SQLite/PostgreSQL -> true,
    // MySQL -> false (har DDL se pehle implicit COMMIT). "Ek migration = ek
    // transaction" ka promise sirf true hone par hi milta hai.
    static bool ddlIsTransactional(const Dialect& dialect);

    // ---- chalana ----
    int migrate();     // pending sab (naya batch) -> kitne chale
    int rollback();    // aakhri batch ka down(), reverse order -> kitne
    int reset();       // sab rollback -> kitne

    // ---- padho ----
    std::vector<MigrationStatus> status() const;
    std::vector<std::string> appliedNames() const;
    std::vector<std::string> pendingNames() const;
    std::size_t appliedCount() const;
    std::size_t pendingCount() const;
    bool isApplied(const std::string& name) const;
    int lastBatch() const;
    int batchCount() const;

private:
    struct Applied {
        std::string name;
        int batch = 0;
        std::string ranAt;
    };
    std::vector<Applied> readApplied() const;
    void record(const std::string& name, int batch);
    void forget(const std::string& name);
    bool tableExists() const;

    Connection& conn_;
    std::string tableName_;
    std::vector<std::unique_ptr<Migration>> migrations_;
    std::vector<std::string> registered_;
};

} // namespace nova
