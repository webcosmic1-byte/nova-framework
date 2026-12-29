#pragma once

// ============================================================
//  <nova/Database.hpp> — ek hi include me poora Database core
//
//      #include <nova/Database.hpp>
//
//      nova::Connection db;
//      db.open(":memory:");
//      db.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");
//      db.query("INSERT INTO t (name) VALUES (?)", {"Ram"});
//      auto rs = db.query("SELECT name FROM t");
//      rs.row(0).getString("name");       // "Ram"
//
//  Andar kya hai:
//      nova::Connection        — open/close, exec, query, transactions, log
//      nova::PreparedStatement — ? binding, step/execute, reset
//      nova::ResultSet         — rows + columns (index ya naam se)
//      nova::Value             — NULL/int/double/text/blob
//      nova::QueryLog          — har statement ka record (sql, time, rows)
//      nova::Driver            — driver interface (SQLite abhi; PG/MySQL aage)
//      nova::SqliteDriver      — SQLite driver
//      nova::PostgresDriver    — PostgreSQL driver (wire protocol v3, TCP socket)
//      nova::MySqlDriver       — MySQL driver (client/server protocol, TCP socket)
//      nova::DriverFactory     — naam se driver
//      nova::Dialect           — SQL dialect (sqlite/postgres/mysql) ka SQL
//      nova::DbError           — error (sqlite code ke saath)
//      nova::QueryBuilder      — Laravel jaisa SQL builder (? binding only)
//      nova::ConnectionPool    — connections ka pool (RAII PooledConnection)
//      nova::Schema            — Laravel jaisa schema builder (Table blueprint)
//      nova::Migration         — migration base (name/up/down)
//      nova::Migrator          — migrate/rollback/reset/status + version table
//      nova::Model             — ORM: table mapping, save/find/delete, soft deletes,
//                                relations (hasOne/hasMany/belongsTo/manyToMany),
//                                eager loading (loadHasMany/loadHasOne/loadBelongsTo)
//      nova::Faker             — fake data helper (word/name/email/date/uuid), seedable
//      nova::Factory           — ek table ke fake rows (define/state/sequence,
//                                make()/create(), seed -> deterministic)
//      nova::Seeder            — named seeder (lambda ya run() override)
//      nova::SeederRunner      — register + run in order, nested call(), SeederError
//
//  Postgres/MySQL drivers seedha wire protocol par chalte hain (koi libpq /
//  libmysqlclient nahi) — DSN: postgres://user:pass@host:port/db
//  aur mysql://user:pass@host:port/db. TLS unsupported hai.
// ============================================================

#include <nova/Database/Connection.hpp>
#include <nova/Database/ConnectionPool.hpp>
#include <nova/Database/DbError.hpp>
#include <nova/Database/Dialect.hpp>
#include <nova/Database/Dsn.hpp>
#include <nova/Database/Driver.hpp>
#include <nova/Database/Factory.hpp>
#include <nova/Database/Faker.hpp>
#include <nova/Database/Migration.hpp>
#include <nova/Database/Model.hpp>
#include <nova/Database/MySqlDriver.hpp>
#include <nova/Database/MySqlProtocol.hpp>
#include <nova/Database/PgProtocol.hpp>
#include <nova/Database/PostgresDriver.hpp>
#include <nova/Database/PreparedStatement.hpp>
#include <nova/Database/QueryBuilder.hpp>
#include <nova/Database/QueryLog.hpp>
#include <nova/Database/ResultSet.hpp>
#include <nova/Database/Schema.hpp>
#include <nova/Database/Seeder.hpp>
#include <nova/Database/SqliteDriver.hpp>
#include <nova/Database/Value.hpp>
