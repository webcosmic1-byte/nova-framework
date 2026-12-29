// ============================================================
//  Migration.cpp — Migrator (migrate / rollback / reset / status)
// ============================================================

#include <nova/Database/Migration.hpp>

#include <nova/Database/DbError.hpp>
#include <nova/Database/ResultSet.hpp>
#include <nova/Database/Schema.hpp>

#include <utility>

namespace nova {

namespace {

std::string quote(const std::string& identifier)
{
    std::string out = "\"";
    for (char c : identifier) {
        if (c == '"') {
            out += "\"\"";
        } else {
            out += c;
        }
    }
    out += "\"";
    return out;
}

} // namespace

// ------------------------------------------------------------
//  CallbackMigration
// ------------------------------------------------------------
CallbackMigration::CallbackMigration(std::string name, MigrationFn up, MigrationFn down)
    : name_(std::move(name)), up_(std::move(up)), down_(std::move(down))
{
}

void CallbackMigration::up(Connection& conn)
{
    if (!up_) {
        throw DbError("migration '" + name_ + "' me up() nahi diya gaya");
    }
    up_(conn);
}

void CallbackMigration::down(Connection& conn)
{
    if (!down_) {
        throw DbError("migration '" + name_ + "' me down() nahi diya gaya");
    }
    down_(conn);
}

// ------------------------------------------------------------
//  Migrator
// ------------------------------------------------------------
Migrator::Migrator(Connection& conn, std::string tableName)
    : conn_(conn), tableName_(std::move(tableName))
{
    Schema::validateIdentifier(tableName_, "migrations table name");
}

Migrator& Migrator::add(const std::string& name, MigrationFn up, MigrationFn down)
{
    if (name.empty()) {
        throw DbError("migration ka naam khaali nahi ho sakta");
    }
    for (const std::string& existing : registered_) {
        if (existing == name) {
            throw DbError("migration '" + name + "' pehle se register hai");
        }
    }
    migrations_.push_back(std::make_unique<CallbackMigration>(name, std::move(up), std::move(down)));
    registered_.push_back(name);
    return *this;
}

Migrator& Migrator::add(std::unique_ptr<Migration> migration)
{
    if (!migration) {
        throw DbError("null migration register nahi ho sakta");
    }
    const std::string name = migration->name();
    if (name.empty()) {
        throw DbError("migration ka naam khaali nahi ho sakta");
    }
    for (const std::string& existing : registered_) {
        if (existing == name) {
            throw DbError("migration '" + name + "' pehle se register hai");
        }
    }
    registered_.push_back(name);
    migrations_.push_back(std::move(migration));
    return *this;
}

std::string Migrator::repositorySql() const
{
    return "CREATE TABLE IF NOT EXISTS " + quote(tableName_) + " ("
           "\"id\" INTEGER PRIMARY KEY AUTOINCREMENT, "
           "\"migration\" TEXT NOT NULL UNIQUE, "
           "\"batch\" INTEGER NOT NULL, "
           "\"ran_at\" TEXT NOT NULL)";
}

void Migrator::ensureRepository()
{
    conn_.exec(repositorySql());
}

bool Migrator::tableExists() const
{
    ResultSet rs = conn_.query(
        "SELECT name FROM sqlite_master WHERE type = 'table' AND name = ?", {tableName_});
    return !rs.empty();
}

std::vector<Migrator::Applied> Migrator::readApplied() const
{
    std::vector<Applied> out;
    if (!tableExists()) {
        return out;
    }
    ResultSet rs = conn_.query("SELECT migration, batch, ran_at FROM " + quote(tableName_)
                               + " ORDER BY batch ASC, id ASC");
    for (std::size_t i = 0; i < rs.rowCount(); ++i) {
        Applied a;
        a.name = rs.row(i).getString("migration");
        a.batch = static_cast<int>(rs.row(i).getInt("batch"));
        a.ranAt = rs.row(i).getString("ran_at");
        out.push_back(a);
    }
    return out;
}

void Migrator::record(const std::string& name, int batch)
{
    conn_.query("INSERT INTO " + quote(tableName_)
                    + " (\"migration\", \"batch\", \"ran_at\") VALUES (?, ?, datetime('now'))",
                {name, batch});
}

void Migrator::forget(const std::string& name)
{
    conn_.query("DELETE FROM " + quote(tableName_) + " WHERE \"migration\" = ?", {name});
}

int Migrator::lastBatch() const
{
    if (!tableExists()) {
        return 0;
    }
    ResultSet rs = conn_.query("SELECT COALESCE(MAX(\"batch\"), 0) AS b FROM " + quote(tableName_));
    if (rs.empty()) {
        return 0;
    }
    return static_cast<int>(rs.row(0).getInt("b"));
}

int Migrator::batchCount() const
{
    if (!tableExists()) {
        return 0;
    }
    ResultSet rs = conn_.query("SELECT COUNT(DISTINCT \"batch\") AS c FROM " + quote(tableName_));
    if (rs.empty()) {
        return 0;
    }
    return static_cast<int>(rs.row(0).getInt("c"));
}

int Migrator::migrate()
{
    ensureRepository();
    const std::vector<Applied> applied = readApplied();
    const int batch = lastBatch() + 1;
    int ran = 0;

    for (const std::unique_ptr<Migration>& migration : migrations_) {
        bool done = false;
        for (const Applied& a : applied) {
            if (a.name == migration->name()) {
                done = true;
                break;
            }
        }
        if (done) {
            continue;
        }
        // Ek migration = ek transaction (SQLite DDL bhi transactional hai).
        // Throw hua to rollback + rethrow; version table me kuch nahi jaata.
        conn_.begin();
        try {
            migration->up(conn_);
            record(migration->name(), batch);
            conn_.commit();
        } catch (...) {
            conn_.rollback();
            throw;
        }
        ++ran;
    }
    return ran;
}

int Migrator::rollback()
{
    if (!tableExists()) {
        return 0;   // kuch applied hi nahi
    }
    const int batch = lastBatch();
    if (batch <= 0) {
        return 0;   // khaali batch -> no-op
    }

    std::vector<std::string> names;
    for (const Applied& a : readApplied()) {
        if (a.batch == batch) {
            names.push_back(a.name);
        }
    }

    int rolled = 0;
    // reverse order me down()
    for (std::size_t i = names.size(); i-- > 0;) {
        Migration* found = nullptr;
        for (const std::unique_ptr<Migration>& migration : migrations_) {
            if (migration->name() == names[i]) {
                found = migration.get();
                break;
            }
        }
        if (found == nullptr) {
            throw DbError("migration '" + names[i] + "' applied hai par registered nahi");
        }
        conn_.begin();
        try {
            found->down(conn_);
            forget(found->name());
            conn_.commit();
        } catch (...) {
            conn_.rollback();
            throw;
        }
        ++rolled;
    }
    return rolled;
}

int Migrator::reset()
{
    int total = 0;
    while (lastBatch() > 0) {
        const int n = rollback();
        if (n == 0) {
            break;   // safety: aage nahi badhna
        }
        total += n;
    }
    return total;
}

std::vector<MigrationStatus> Migrator::status() const
{
    const std::vector<Applied> applied = readApplied();
    std::vector<MigrationStatus> out;
    out.reserve(migrations_.size());
    for (const std::unique_ptr<Migration>& migration : migrations_) {
        MigrationStatus s;
        s.name = migration->name();
        for (const Applied& a : applied) {
            if (a.name == s.name) {
                s.applied = true;
                s.batch = a.batch;
                s.ranAt = a.ranAt;
                break;
            }
        }
        out.push_back(s);
    }
    return out;
}

std::vector<std::string> Migrator::appliedNames() const
{
    std::vector<std::string> out;
    for (const Applied& a : readApplied()) {
        out.push_back(a.name);
    }
    return out;
}

std::vector<std::string> Migrator::pendingNames() const
{
    const std::vector<Applied> applied = readApplied();
    std::vector<std::string> out;
    for (const std::unique_ptr<Migration>& migration : migrations_) {
        bool done = false;
        for (const Applied& a : applied) {
            if (a.name == migration->name()) {
                done = true;
                break;
            }
        }
        if (!done) {
            out.push_back(migration->name());
        }
    }
    return out;
}

std::size_t Migrator::appliedCount() const
{
    const std::vector<Applied> applied = readApplied();
    std::size_t count = 0;
    for (const std::unique_ptr<Migration>& migration : migrations_) {
        for (const Applied& a : applied) {
            if (a.name == migration->name()) {
                ++count;
                break;
            }
        }
    }
    return count;
}

std::size_t Migrator::pendingCount() const
{
    return migrations_.size() - appliedCount();
}

bool Migrator::isApplied(const std::string& name) const
{
    for (const Applied& a : readApplied()) {
        if (a.name == name) {
            return true;
        }
    }
    return false;
}

} // namespace nova
