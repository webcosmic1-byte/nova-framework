#pragma once

// ============================================================
//  nova::Dsn — ek chhota shared DSN parser (Postgres + MySQL)
//
//  Format:
//      postgres://user:password@host:port/dbname?sslmode=disable
//      mysql://user:password@host:port/dbname
//
//  - port na ho to default (postgres 5432, mysql 3306)
//  - password me '@' ya ':' ho to percent-encoding (%40) use karo
//  - query params optional hain, ek map me aa jaate hain
// ============================================================

#include <map>
#include <string>

#include <nova/Database/DbError.hpp>

namespace nova {

struct Dsn {
    std::string scheme;    // "postgres" / "mysql"
    std::string user;
    std::string password;
    std::string host = "localhost";
    int port = 0;
    std::string database;
    std::map<std::string, std::string> params;
};

// Scheme galat / host khaali / port galat -> nova::DbError.
Dsn parseDsn(const std::string& dsn, const std::string& expectedScheme, int defaultPort);

// "%40" -> "@" (baaki bytes waise hi rehte hain)
std::string dsnDecode(const std::string& text);

// ============================================================
//  TLS (sslmode) + timeouts — DSN params se
//
//  postgres: sslmode=disable|allow|prefer|require|verify-ca|verify-full  (default prefer)
//  mysql:    ssl-mode=DISABLED|PREFERRED|REQUIRED|VERIFY_CA|VERIFY_IDENTITY,
//            ya shortcut ssl=1/0                                        (default PREFERRED)
//  dono:     connect_timeout=10  read_timeout=0  write_timeout=0  (seconds,
//            0 = koi timeout nahi)
//
//  Galat value -> nova::DbError (value + allowed list ke saath).
// ============================================================

struct SslConfig {
    bool wantTls = false;    // TLS handshake try karna hai?
    bool requireTls = false; // server SSL na de to error (prefer/allow me fallback ok)
    bool verifyPeer = false; // certificate chain verify karo (verify-ca / VERIFY_CA+)
    bool verifyHost = false; // certificate ka hostname bhi match karo (verify-full / VERIFY_IDENTITY)
    std::string mode;        // DSN me jo value aayi (ya default) — error messages ke liye
};

// Postgres ka sslmode (default "prefer")
SslConfig parsePgSslMode(const std::map<std::string, std::string>& params);

// MySQL ka ssl-mode / ssl= (default "PREFERRED")
SslConfig parseMySqlSslMode(const std::map<std::string, std::string>& params);

// Timeouts (milliseconds). connect 10s default; read/write 0 = no timeout.
struct Timeouts {
    int connectMs = 10000;
    int readMs = 0;
    int writeMs = 0;
};

Timeouts parseTimeouts(const std::map<std::string, std::string>& params);

// Ye DSN params server ko startup/connect me nahi bhejne (client-side only hain).
bool isClientOnlyParam(const std::string& key);

} // namespace nova
