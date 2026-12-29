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

} // namespace nova
