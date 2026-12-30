// ============================================================
//  DialectTest — nova::Dialect + Schema/Migrator ka dialect-aware SQL
//
//  Koi server nahi chahiye: sirf SQL generation check hoti hai
//  (postgres/mysql ke liye bina connection), aur SQLite par ek asli
//  :memory: connection se dialect + catalog queries verify hoti hain.
// ============================================================

#include <nova/Database.hpp>
#include <nova/Test.hpp>

#include <string>
#include <vector>

namespace {

bool contains(const std::string& haystack, const std::string& needle)
{
    return haystack.find(needle) != std::string::npos;
}

nova::Dialect sqliteDialect() { return nova::Dialect::forDriver("sqlite"); }
nova::Dialect postgresDialect() { return nova::Dialect::forDriver("postgres"); }
nova::Dialect mysqlDialect() { return nova::Dialect::forDriver("mysql"); }

} // namespace

NOVA_TEST_MAIN("nova::Dialect (sqlite / postgres / mysql SQL)")
{
    // ============================================================
    //  A. forDriver + alias + unknown
    // ============================================================
    {
        NOVA_CHECK_STR_EQ(sqliteDialect().name(), std::string("sqlite"));
        NOVA_CHECK_STR_EQ(postgresDialect().name(), std::string("postgres"));
        NOVA_CHECK_STR_EQ(mysqlDialect().name(), std::string("mysql"));

        // aliases
        NOVA_CHECK_STR_EQ(nova::Dialect::forDriver("postgresql").name(), std::string("postgres"));
        NOVA_CHECK_STR_EQ(nova::Dialect::forDriver("pg").name(), std::string("postgres"));
        NOVA_CHECK_STR_EQ(nova::Dialect::forDriver("PostgreSQL").name(), std::string("postgres"));
        NOVA_CHECK_STR_EQ(nova::Dialect::forDriver("").name(), std::string("sqlite"));

        NOVA_CHECK_TRUE(sqliteDialect().isSqlite());
        NOVA_CHECK_TRUE(postgresDialect().isPostgres());
        NOVA_CHECK_TRUE(mysqlDialect().isMySql());

        // unknown driver -> DbError
        NOVA_CHECK_THROWS(nova::Dialect::forDriver("oracle"));
        NOVA_CHECK_THROWS(nova::Dialect::forDriver("mssql"));
    }

    // ============================================================
    //  B. typeName — har column kind, teeno dialect
    // ============================================================
    {
        using CT = nova::Dialect::ColumnType;

        const nova::Dialect lite = sqliteDialect();
        NOVA_CHECK_STR_EQ(lite.typeName(CT::Integer), std::string("INTEGER"));
        NOVA_CHECK_STR_EQ(lite.typeName(CT::BigInteger), std::string("BIGINT"));
        NOVA_CHECK_STR_EQ(lite.typeName(CT::String, 100), std::string("VARCHAR(100)"));
        NOVA_CHECK_STR_EQ(lite.typeName(CT::Text), std::string("TEXT"));
        NOVA_CHECK_STR_EQ(lite.typeName(CT::Boolean), std::string("BOOLEAN"));
        NOVA_CHECK_STR_EQ(lite.typeName(CT::Float), std::string("FLOAT"));
        NOVA_CHECK_STR_EQ(lite.typeName(CT::Double), std::string("DOUBLE"));
        NOVA_CHECK_STR_EQ(lite.typeName(CT::Decimal, 0, 10, 2), std::string("DECIMAL(10, 2)"));
        NOVA_CHECK_STR_EQ(lite.typeName(CT::Timestamp), std::string("TIMESTAMP"));
        NOVA_CHECK_STR_EQ(lite.typeName(CT::DateTime), std::string("DATETIME"));
        NOVA_CHECK_STR_EQ(lite.typeName(CT::Json), std::string("JSON"));
        NOVA_CHECK_STR_EQ(lite.typeName(CT::Blob), std::string("BLOB"));

        const nova::Dialect pg = postgresDialect();
        NOVA_CHECK_STR_EQ(pg.typeName(CT::Integer), std::string("INTEGER"));
        NOVA_CHECK_STR_EQ(pg.typeName(CT::BigInteger), std::string("BIGINT"));
        NOVA_CHECK_STR_EQ(pg.typeName(CT::String, 100), std::string("VARCHAR(100)"));
        NOVA_CHECK_STR_EQ(pg.typeName(CT::Text), std::string("TEXT"));
        NOVA_CHECK_STR_EQ(pg.typeName(CT::Boolean), std::string("BOOLEAN"));
        NOVA_CHECK_STR_EQ(pg.typeName(CT::Float), std::string("REAL"));
        NOVA_CHECK_STR_EQ(pg.typeName(CT::Double), std::string("DOUBLE PRECISION"));
        NOVA_CHECK_STR_EQ(pg.typeName(CT::Decimal, 0, 10, 2), std::string("NUMERIC(10, 2)"));
        NOVA_CHECK_STR_EQ(pg.typeName(CT::Timestamp), std::string("TIMESTAMP"));
        NOVA_CHECK_STR_EQ(pg.typeName(CT::DateTime), std::string("TIMESTAMP"));
        NOVA_CHECK_STR_EQ(pg.typeName(CT::Json), std::string("JSONB"));
        NOVA_CHECK_STR_EQ(pg.typeName(CT::Blob), std::string("BYTEA"));

        const nova::Dialect my = mysqlDialect();
        NOVA_CHECK_STR_EQ(my.typeName(CT::Integer), std::string("INT"));
        NOVA_CHECK_STR_EQ(my.typeName(CT::BigInteger), std::string("BIGINT"));
        NOVA_CHECK_STR_EQ(my.typeName(CT::String, 100), std::string("VARCHAR(100)"));
        NOVA_CHECK_STR_EQ(my.typeName(CT::Text), std::string("TEXT"));
        NOVA_CHECK_STR_EQ(my.typeName(CT::Boolean), std::string("TINYINT(1)"));
        NOVA_CHECK_STR_EQ(my.typeName(CT::Float), std::string("FLOAT"));
        NOVA_CHECK_STR_EQ(my.typeName(CT::Double), std::string("DOUBLE"));
        NOVA_CHECK_STR_EQ(my.typeName(CT::Decimal, 0, 10, 2), std::string("DECIMAL(10, 2)"));
        NOVA_CHECK_STR_EQ(my.typeName(CT::Timestamp), std::string("DATETIME"));
        NOVA_CHECK_STR_EQ(my.typeName(CT::DateTime), std::string("DATETIME"));
        NOVA_CHECK_STR_EQ(my.typeName(CT::Json), std::string("JSON"));
        NOVA_CHECK_STR_EQ(my.typeName(CT::Blob), std::string("LONGBLOB"));
    }

    // ============================================================
    //  C. autoincrement syntax
    // ============================================================
    {
        NOVA_CHECK_STR_EQ(sqliteDialect().autoIncrementColumn("id"),
                          std::string("\"id\" INTEGER PRIMARY KEY AUTOINCREMENT"));
        NOVA_CHECK_STR_EQ(postgresDialect().autoIncrementColumn("id"),
                          std::string("\"id\" BIGSERIAL PRIMARY KEY"));
        NOVA_CHECK_STR_EQ(mysqlDialect().autoIncrementColumn("id"),
                          std::string("`id` BIGINT NOT NULL AUTO_INCREMENT PRIMARY KEY"));

        NOVA_CHECK_STR_EQ(sqliteDialect().autoIncrementType(), std::string("INTEGER"));
        NOVA_CHECK_STR_EQ(postgresDialect().autoIncrementType(), std::string("BIGSERIAL"));
        NOVA_CHECK_STR_EQ(mysqlDialect().autoIncrementType(), std::string("BIGINT"));
    }

    // ============================================================
    //  D. quoteIdentifier (embedded quote escape ke saath)
    // ============================================================
    {
        NOVA_CHECK_STR_EQ(sqliteDialect().quoteIdentifier("users"), std::string("\"users\""));
        NOVA_CHECK_STR_EQ(postgresDialect().quoteIdentifier("users"), std::string("\"users\""));
        NOVA_CHECK_STR_EQ(mysqlDialect().quoteIdentifier("users"), std::string("`users`"));

        NOVA_CHECK_STR_EQ(sqliteDialect().quoteIdentifier("we\"ird"), std::string("\"we\"\"ird\""));
        NOVA_CHECK_STR_EQ(postgresDialect().quoteIdentifier("we\"ird"), std::string("\"we\"\"ird\""));
        NOVA_CHECK_STR_EQ(mysqlDialect().quoteIdentifier("we`ird"), std::string("`we``ird`"));
    }

    // ============================================================
    //  E. currentTimestamp
    // ============================================================
    {
        NOVA_CHECK_STR_EQ(sqliteDialect().currentTimestamp(), std::string("datetime('now')"));
        NOVA_CHECK_STR_EQ(postgresDialect().currentTimestamp(), std::string("CURRENT_TIMESTAMP"));
        NOVA_CHECK_STR_EQ(mysqlDialect().currentTimestamp(), std::string("NOW()"));
    }

    // ============================================================
    //  F. catalog SQL strings
    // ============================================================
    {
        NOVA_CHECK(contains(sqliteDialect().hasTableSql(), "sqlite_master"));
        NOVA_CHECK(contains(postgresDialect().hasTableSql(), "information_schema.tables"));
        NOVA_CHECK(contains(postgresDialect().hasTableSql(), "current_schema()"));
        NOVA_CHECK(contains(mysqlDialect().hasTableSql(), "information_schema.tables"));
        NOVA_CHECK(contains(mysqlDialect().hasTableSql(), "DATABASE()"));

        NOVA_CHECK(contains(sqliteDialect().hasColumnSql(), "pragma_table_info"));
        NOVA_CHECK(contains(postgresDialect().hasColumnSql(), "information_schema.columns"));
        NOVA_CHECK(contains(postgresDialect().hasColumnSql(), "current_schema()"));
        NOVA_CHECK(contains(mysqlDialect().hasColumnSql(), "information_schema.columns"));
        NOVA_CHECK(contains(mysqlDialect().hasColumnSql(), "DATABASE()"));

        NOVA_CHECK(contains(sqliteDialect().tableListSql(), "sqlite_master"));
        NOVA_CHECK(contains(postgresDialect().tableListSql(), "information_schema.tables"));
        NOVA_CHECK(contains(mysqlDialect().tableListSql(), "information_schema.tables"));

        NOVA_CHECK(contains(sqliteDialect().columnListSql(), "pragma_table_info"));
        NOVA_CHECK(contains(postgresDialect().columnListSql(), "information_schema.columns"));
        NOVA_CHECK(contains(mysqlDialect().columnListSql(), "information_schema.columns"));
    }

    // ============================================================
    //  G. capability flags
    // ============================================================
    {
        NOVA_CHECK_TRUE(sqliteDialect().supportsIndexIfNotExists());
        NOVA_CHECK_TRUE(postgresDialect().supportsIndexIfNotExists());
        NOVA_CHECK_FALSE(mysqlDialect().supportsIndexIfNotExists());

        NOVA_CHECK_TRUE(sqliteDialect().supportsAddColumn());
        NOVA_CHECK_TRUE(postgresDialect().supportsAddColumn());
        NOVA_CHECK_TRUE(mysqlDialect().supportsAddColumn());

        NOVA_CHECK_TRUE(sqliteDialect().supportsRenameColumn());
        NOVA_CHECK_TRUE(postgresDialect().supportsRenameColumn());
        NOVA_CHECK_TRUE(mysqlDialect().supportsRenameColumn());

        NOVA_CHECK_TRUE(sqliteDialect().supportsDropColumn());
        NOVA_CHECK_TRUE(postgresDialect().supportsDropColumn());
        NOVA_CHECK_TRUE(mysqlDialect().supportsDropColumn());
    }

    // ============================================================
    //  H. Schema::createStatements — postgres / mysql / sqlite
    //     (bina connection, sirf SQL)
    // ============================================================
    const auto blueprint = [](nova::Table& t) {
        t.increments();
        t.string("name", 100).nullable();
        t.string("email").unique();
        t.integer("age").defaultTo(18);
        t.boolean("active").defaultTo(true);
        t.decimal("balance", 10, 2).defaultTo(0.0);
        t.text("bio").nullable();
        t.timestamp("created_at").nullable();
        t.json("meta").nullable();
        t.blob("avatar").nullable();
        t.floatType("ratio").defaultTo(1.5);
        t.doubleType("score").defaultTo(0.0);
        t.bigInteger("big").nullable();
        t.index({"email", "age"});
    };

    {
        // ---- sqlite (pehle jaisa hi) ----
        const std::vector<std::string> stmts =
            nova::Schema::createStatements(sqliteDialect(), "users", blueprint);
        NOVA_CHECK_EQ(stmts.size(), 2u);
        const std::string create = stmts[0];
        NOVA_CHECK(contains(create, "CREATE TABLE \"users\" ("));
        NOVA_CHECK(contains(create, "\"id\" INTEGER PRIMARY KEY AUTOINCREMENT"));
        NOVA_CHECK(contains(create, "\"name\" VARCHAR(100)"));
        NOVA_CHECK(contains(create, "\"active\" BOOLEAN DEFAULT 1"));
        NOVA_CHECK(contains(create, "\"balance\" DECIMAL(10, 2) DEFAULT 0"));
        NOVA_CHECK(contains(create, "\"meta\" JSON"));
        NOVA_CHECK(contains(create, "\"avatar\" BLOB"));
        NOVA_CHECK(contains(stmts[1], "CREATE INDEX IF NOT EXISTS \"users_email_age_index\""));
    }

    {
        // ---- postgres ----
        const std::vector<std::string> stmts =
            nova::Schema::createStatements(postgresDialect(), "users", blueprint);
        NOVA_CHECK_EQ(stmts.size(), 2u);
        const std::string create = stmts[0];
        NOVA_CHECK(contains(create, "CREATE TABLE \"users\" ("));
        NOVA_CHECK(contains(create, "\"id\" BIGSERIAL PRIMARY KEY"));
        NOVA_CHECK(contains(create, "\"name\" VARCHAR(100)"));
        NOVA_CHECK(contains(create, "\"email\" VARCHAR(255) UNIQUE"));
        NOVA_CHECK(contains(create, "\"age\" INTEGER DEFAULT 18"));
        NOVA_CHECK(contains(create, "\"active\" BOOLEAN DEFAULT TRUE"));
        NOVA_CHECK(contains(create, "\"balance\" NUMERIC(10, 2) DEFAULT 0"));
        NOVA_CHECK(contains(create, "\"bio\" TEXT"));
        NOVA_CHECK(contains(create, "\"created_at\" TIMESTAMP"));
        NOVA_CHECK(contains(create, "\"meta\" JSONB"));
        NOVA_CHECK(contains(create, "\"avatar\" BYTEA"));
        NOVA_CHECK(contains(create, "\"ratio\" REAL DEFAULT 1.5"));
        NOVA_CHECK(contains(create, "\"score\" DOUBLE PRECISION"));
        NOVA_CHECK(contains(create, "\"big\" BIGINT"));
        NOVA_CHECK(!contains(create, "AUTOINCREMENT"));
        NOVA_CHECK(contains(stmts[1], "CREATE INDEX IF NOT EXISTS \"users_email_age_index\""));
        NOVA_CHECK(contains(stmts[1], "ON \"users\" (\"email\", \"age\")"));
    }

    {
        // ---- mysql ----
        const std::vector<std::string> stmts =
            nova::Schema::createStatements(mysqlDialect(), "users", blueprint);
        NOVA_CHECK_EQ(stmts.size(), 2u);
        const std::string create = stmts[0];
        NOVA_CHECK(contains(create, "CREATE TABLE `users` ("));
        NOVA_CHECK(contains(create, "`id` BIGINT NOT NULL AUTO_INCREMENT PRIMARY KEY"));
        NOVA_CHECK(contains(create, "`name` VARCHAR(100)"));
        NOVA_CHECK(contains(create, "`email` VARCHAR(255) UNIQUE"));
        NOVA_CHECK(contains(create, "`age` INT DEFAULT 18"));
        NOVA_CHECK(contains(create, "`active` TINYINT(1) DEFAULT 1"));
        NOVA_CHECK(contains(create, "`balance` DECIMAL(10, 2) DEFAULT 0"));
        NOVA_CHECK(contains(create, "`bio` TEXT"));
        NOVA_CHECK(contains(create, "`created_at` DATETIME"));
        NOVA_CHECK(contains(create, "`meta` JSON"));
        NOVA_CHECK(contains(create, "`avatar` LONGBLOB"));
        NOVA_CHECK(contains(create, "`score` DOUBLE"));
        NOVA_CHECK(contains(create, "`big` BIGINT"));
        // MySQL me CREATE INDEX IF NOT EXISTS nahi hota
        NOVA_CHECK(!contains(create, "AUTOINCREMENT"));
        NOVA_CHECK_STR_EQ(stmts[1], std::string("CREATE INDEX `users_email_age_index` ON `users` (`email`, `age`)"));
        NOVA_CHECK(!contains(stmts[1], "IF NOT EXISTS"));
    }

    // ============================================================
    //  I. Schema::alterStatements — per dialect
    // ============================================================
    {
        const auto alter = [](nova::Table& t) {
            t.string("nickname").nullable();
            t.integer("score").defaultTo(0).index();
            t.renameColumn("nickname", "handle");
            t.dropColumn("score");
        };

        const std::vector<std::string> lite =
            nova::Schema::alterStatements(sqliteDialect(), "users", alter);
        NOVA_CHECK_EQ(lite.size(), 5u);
        NOVA_CHECK_STR_EQ(lite[0], std::string("ALTER TABLE \"users\" ADD COLUMN \"nickname\" VARCHAR(255)"));
        NOVA_CHECK_STR_EQ(lite[1], std::string("ALTER TABLE \"users\" ADD COLUMN \"score\" INTEGER DEFAULT 0"));
        NOVA_CHECK_STR_EQ(lite[2], std::string("ALTER TABLE \"users\" RENAME COLUMN \"nickname\" TO \"handle\""));
        NOVA_CHECK_STR_EQ(lite[3], std::string("ALTER TABLE \"users\" DROP COLUMN \"score\""));
        NOVA_CHECK_STR_EQ(lite[4], std::string("CREATE INDEX IF NOT EXISTS \"users_score_index\" ON \"users\" (\"score\")"));

        const std::vector<std::string> pg =
            nova::Schema::alterStatements(postgresDialect(), "users", alter);
        NOVA_CHECK_EQ(pg.size(), 5u);
        NOVA_CHECK_STR_EQ(pg[0], std::string("ALTER TABLE \"users\" ADD COLUMN \"nickname\" VARCHAR(255)"));
        NOVA_CHECK_STR_EQ(pg[1], std::string("ALTER TABLE \"users\" ADD COLUMN \"score\" INTEGER DEFAULT 0"));
        NOVA_CHECK_STR_EQ(pg[2], std::string("ALTER TABLE \"users\" RENAME COLUMN \"nickname\" TO \"handle\""));
        NOVA_CHECK_STR_EQ(pg[3], std::string("ALTER TABLE \"users\" DROP COLUMN \"score\""));
        NOVA_CHECK_STR_EQ(pg[4], std::string("CREATE INDEX IF NOT EXISTS \"users_score_index\" ON \"users\" (\"score\")"));

        const std::vector<std::string> my =
            nova::Schema::alterStatements(mysqlDialect(), "users", alter);
        NOVA_CHECK_EQ(my.size(), 5u);
        NOVA_CHECK_STR_EQ(my[0], std::string("ALTER TABLE `users` ADD COLUMN `nickname` VARCHAR(255)"));
        NOVA_CHECK_STR_EQ(my[1], std::string("ALTER TABLE `users` ADD COLUMN `score` INT DEFAULT 0"));
        NOVA_CHECK_STR_EQ(my[2], std::string("ALTER TABLE `users` RENAME COLUMN `nickname` TO `handle`"));
        NOVA_CHECK_STR_EQ(my[3], std::string("ALTER TABLE `users` DROP COLUMN `score`"));
        NOVA_CHECK_STR_EQ(my[4], std::string("CREATE INDEX `users_score_index` ON `users` (`score`)"));
    }

    // ============================================================
    //  J. Alter path ke DbError me dialect ka naam aata hai
    // ============================================================
    {
        const auto badAlter = [](nova::Table& t) { t.primary({"id"}); };
        NOVA_CHECK_THROWS(nova::Schema::alterStatements(postgresDialect(), "users", badAlter));
        NOVA_CHECK_THROWS(nova::Schema::alterStatements(mysqlDialect(), "users", badAlter));

        try {
            nova::Schema::alterStatements(mysqlDialect(), "users", badAlter);
        } catch (const nova::DbError& e) {
            NOVA_CHECK(contains(std::string(e.what()), "mysql"));
        }

        const auto badPkColumn = [](nova::Table& t) { t.integer("code").primary(); };
        try {
            nova::Schema::alterStatements(postgresDialect(), "users", badPkColumn);
        } catch (const nova::DbError& e) {
            NOVA_CHECK(contains(std::string(e.what()), "postgres"));
        }
    }

    // ============================================================
    //  K. Migrator ka version-table SQL + record timestamp
    // ============================================================
    {
        const std::string liteRepo = nova::Migrator::repositorySql(sqliteDialect(), "migrations");
        NOVA_CHECK_STR_EQ(liteRepo,
                          std::string("CREATE TABLE IF NOT EXISTS \"migrations\" ("
                                      "\"id\" INTEGER PRIMARY KEY AUTOINCREMENT, "
                                      "\"migration\" TEXT NOT NULL UNIQUE, "
                                      "\"batch\" INTEGER NOT NULL, "
                                      "\"ran_at\" TEXT NOT NULL)"));

        const std::string pgRepo = nova::Migrator::repositorySql(postgresDialect(), "migrations");
        NOVA_CHECK(contains(pgRepo, "\"id\" BIGSERIAL PRIMARY KEY"));
        NOVA_CHECK(contains(pgRepo, "\"migration\" TEXT NOT NULL UNIQUE"));
        NOVA_CHECK(contains(pgRepo, "\"batch\" INTEGER NOT NULL"));
        NOVA_CHECK(contains(pgRepo, "\"ran_at\" TEXT NOT NULL"));
        NOVA_CHECK(!contains(pgRepo, "AUTOINCREMENT"));

        const std::string myRepo = nova::Migrator::repositorySql(mysqlDialect(), "migrations");
        NOVA_CHECK(contains(myRepo, "CREATE TABLE IF NOT EXISTS `migrations` ("));
        NOVA_CHECK(contains(myRepo, "`id` BIGINT NOT NULL AUTO_INCREMENT PRIMARY KEY"));
        NOVA_CHECK(contains(myRepo, "`migration` VARCHAR(255) NOT NULL UNIQUE"));
        NOVA_CHECK(contains(myRepo, "`batch` INT NOT NULL"));
        NOVA_CHECK(contains(myRepo, "`ran_at` TEXT NOT NULL"));
        NOVA_CHECK(!contains(myRepo, "AUTOINCREMENT"));

        // record() ka timestamp per dialect
        NOVA_CHECK(contains(nova::Migrator::recordSql(sqliteDialect(), "migrations"), "datetime('now')"));
        NOVA_CHECK(contains(nova::Migrator::recordSql(postgresDialect(), "migrations"), "CURRENT_TIMESTAMP"));
        NOVA_CHECK(contains(nova::Migrator::recordSql(mysqlDialect(), "migrations"), "NOW()"));
    }

    // ============================================================
    //  L. Asli SQLite connection: dialect + catalog queries
    // ============================================================
    {
        nova::Connection db;
        db.open(":memory:");
        NOVA_CHECK_STR_EQ(db.dialect().name(), std::string("sqlite"));
        NOVA_CHECK_TRUE(db.dialect().isSqlite());

        nova::Schema::create(db, "users", [](nova::Table& t) {
            t.increments();
            t.string("name", 100).nullable();
            t.integer("age").defaultTo(18);
            t.index({"age"});
        });

        NOVA_CHECK_TRUE(nova::Schema::hasTable(db, "users"));
        NOVA_CHECK_FALSE(nova::Schema::hasTable(db, "nahi_hai"));
        NOVA_CHECK_TRUE(nova::Schema::hasColumn(db, "users", "name"));
        NOVA_CHECK_FALSE(nova::Schema::hasColumn(db, "users", "nope"));
        NOVA_CHECK_TRUE(db.dialect().hasTable(db, "users"));
        NOVA_CHECK_TRUE(db.dialect().hasColumn(db, "users", "age"));

        const std::vector<std::string> cols = nova::Schema::columns(db, "users");
        NOVA_CHECK_EQ(cols.size(), 3u);
        NOVA_CHECK_STR_EQ(cols[0], std::string("id"));
        NOVA_CHECK_STR_EQ(cols[1], std::string("name"));
        NOVA_CHECK_STR_EQ(cols[2], std::string("age"));

        const std::vector<std::string> tables = nova::Schema::tables(db);
        NOVA_CHECK_EQ(tables.size(), 1u);
        NOVA_CHECK_STR_EQ(tables[0], std::string("users"));

        nova::Schema::table(db, "users", [](nova::Table& t) {
            t.string("nickname").nullable();
            t.renameColumn("nickname", "handle");
        });
        NOVA_CHECK_TRUE(nova::Schema::hasColumn(db, "users", "handle"));
        NOVA_CHECK_FALSE(nova::Schema::hasColumn(db, "users", "nickname"));

        nova::Schema::rename(db, "users", "people");
        NOVA_CHECK_TRUE(nova::Schema::hasTable(db, "people"));
        NOVA_CHECK_FALSE(nova::Schema::hasTable(db, "users"));

        // Migrator bhi SQLite dialect par hi chalta hai
        nova::Migrator m(db);
        NOVA_CHECK_STR_EQ(m.repositorySql(), nova::Migrator::repositorySql(sqliteDialect(), "migrations"));
        m.add("001_people", [](nova::Connection& c) {
            nova::Schema::create(c, "teams", [](nova::Table& t) {
                t.increments();
                t.string("title", 50).notNull();
            });
        }, [](nova::Connection& c) { nova::Schema::dropIfExists(c, "teams"); });
        NOVA_CHECK_EQ(m.migrate(), 1);
        NOVA_CHECK_EQ(m.appliedCount(), 1u);
        NOVA_CHECK_TRUE(nova::Schema::hasTable(db, "teams"));
        NOVA_CHECK_TRUE(m.isApplied("001_people"));
        NOVA_CHECK_EQ(m.rollback(), 1);
        NOVA_CHECK_FALSE(nova::Schema::hasTable(db, "teams"));

        db.close();
    }
}

NOVA_TEST_END()
