#pragma once

// ============================================================
//  nova::PostgresDriver — PostgreSQL driver, seedha wire protocol v3 par
//
//  Koi libpq nahi — sirf TCP socket + PostgreSQL v3 protocol ke messages.
//  DSN: postgres://user:password@host:port/dbname?param=value  (port 5432)
//
//  Auth: AuthenticationOk, cleartext, MD5, SCRAM-SHA-256.
//  TLS: DSN `sslmode=disable|allow|prefer|require|verify-ca|verify-full`
//  (default prefer). OpenSSL ke bina build hua ho to require+ par saaf DbError,
//  disable/allow/prefer plaintext par chalte hain.
//  Timeouts: `connect_timeout=10` (seconds), `read_timeout` / `write_timeout`.
//
//      nova::Connection db;
//      db.openDriver("postgres", "postgres://nova:secret@127.0.0.1:5432/app");
//      db.exec("CREATE TABLE t (id serial PRIMARY KEY, name text)");
//      auto rs = db.query("SELECT id, name FROM t WHERE name = ?", {"Ram"});
//      db.lastInsertId();     // best effort: SELECT LASTVAL()
// ============================================================

#include <nova/Database/Driver.hpp>
#include <nova/Database/Dsn.hpp>
#include <nova/Database/PgProtocol.hpp>
#include <nova/Database/SocketStream.hpp>

#include <memory>
#include <string>
#include <vector>

namespace nova {

namespace pg {

// SSLRequest: [int32 length = 8][int32 code = 80877103] — big-endian, 8 bytes.
// TCP connect ke baad, startup message se pehle bheja jaata hai.
std::string sslRequest();

} // namespace pg

class PostgresDriver : public Driver {
public:
    PostgresDriver() = default;
    ~PostgresDriver() override;

    const char* name() const override { return "postgres"; }

    void open(const std::string& dsn) override;
    void close() override;
    bool isOpen() const override { return sock_.isOpen() && ready_; }

    void exec(const std::string& sql) override;
    ResultSet query(const std::string& sql, const std::vector<Value>& params) override;
    std::unique_ptr<Statement> prepare(const std::string& sql) override;

    // NOTE: ye ek CONST getter hai lekin server se baat karta hai — "SELECT
    // LASTVAL()" chala kar usi session ka last sequence value laata hai.
    // Limitation: aborted transaction me ye query fail hoti hai aur 0 laut aata
    // hai (0 = "koi sequence use nahi hui" se distinguish nahi hota). Insert ke
    // baad, commit ke pehle padhna sabse safe hai.
    long long lastInsertId() const override;
    long long changes() const override { return changes_; }

    void begin() override;
    void commit() override;
    void rollback() override;
    void savepoint(const std::string& name) override;
    void releaseSavepoint(const std::string& name) override;
    void rollbackTo(const std::string& name) override;

    // ---- driver ke andar ka kaam (PgStatement bhi use karta hai) ----
    void sendMessage(char type, const std::string& payload);
    std::string readMessage(char& type);

    // Simple query protocol ('Q'): ek ya zyada statement, result optional.
    void simpleQuery(const std::string& sql, ResultSet* out, bool trackChanges = true);

    // Extended query protocol (Parse/Bind/Describe/Execute/Sync) — params ke saath.
    ResultSet extendedQuery(const std::string& sql, const std::vector<Value>& params,
                            std::vector<pg::ColumnDesc>* columnsOut);

    long long lastChanges() const { return lastChanges_; }

private:
    void authenticate();
    void drainUntilReady();

    SocketStream sock_;
    bool ready_ = false;
    long long changes_ = 0;
    long long lastChanges_ = 0;

    // SCRAM state
    std::string scramUser_;
    std::string scramClientFirstBare_;
    std::string scramNonce_;
    bool scramStarted_ = false;
};

} // namespace nova
