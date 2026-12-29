// ============================================================
//  SchemaBuilderTest — nova::Schema / nova::Table / nova::Column
//
//  Do hisse:
//    1) SQL generation bina DB (Table::toSql) — kya statement banega
//    2) Asli SQLite (:memory:) par create / alter / drop / rename
//
//  Koi fixed path nahi — sab ":memory:".
// ============================================================

#include <nova/Database.hpp>
#include <nova/Test.hpp>

#include <string>
#include <vector>

NOVA_TEST_MAIN("nova::Schema (schema builder + alter)")
{
    // ============================================================
    //  A. SQL generation (bina connection)
    // ============================================================
    {
        nova::Table t("users");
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
        t.datetime("seen_at").nullable();
        t.bigInteger("big").nullable();
        t.raw("extra", "VARCHAR(5)").nullable();

        const std::string sql = t.toSql();
        NOVA_CHECK(sql.find("CREATE TABLE \"users\"") != std::string::npos);
        NOVA_CHECK(sql.find("\"id\" INTEGER PRIMARY KEY AUTOINCREMENT") != std::string::npos);
        NOVA_CHECK(sql.find("\"name\" VARCHAR(100)") != std::string::npos);
        NOVA_CHECK(sql.find("\"email\" VARCHAR(255) UNIQUE") != std::string::npos);
        NOVA_CHECK(sql.find("\"age\" INTEGER DEFAULT 18") != std::string::npos);
        NOVA_CHECK(sql.find("\"active\" BOOLEAN DEFAULT 1") != std::string::npos);
        NOVA_CHECK(sql.find("\"balance\" DECIMAL(10, 2) DEFAULT 0") != std::string::npos);
        NOVA_CHECK(sql.find("\"bio\" TEXT") != std::string::npos);
        NOVA_CHECK(sql.find("\"created_at\" TIMESTAMP") != std::string::npos);
        NOVA_CHECK(sql.find("\"meta\" JSON") != std::string::npos);
        NOVA_CHECK(sql.find("\"avatar\" BLOB") != std::string::npos);
        NOVA_CHECK(sql.find("\"ratio\" FLOAT DEFAULT 1.5") != std::string::npos);
        NOVA_CHECK(sql.find("\"score\" DOUBLE") != std::string::npos);
        NOVA_CHECK(sql.find("\"seen_at\" DATETIME") != std::string::npos);
        NOVA_CHECK(sql.find("\"big\" BIGINT") != std::string::npos);
        NOVA_CHECK(sql.find("\"extra\" VARCHAR(5)") != std::string::npos);
        // nullable() se NOT NULL nahi aata, nullable(false) se aata hai
        NOVA_CHECK(sql.find("\"name\" VARCHAR(100) NOT NULL") == std::string::npos);

        NOVA_CHECK_EQ(t.columns().size(), 15u);
        NOVA_CHECK_STR_EQ(t.columns()[1].name(), "name");
        NOVA_CHECK_STR_EQ(t.columns()[1].type(), "VARCHAR(100)");
        NOVA_CHECK_TRUE(t.columns()[1].isNullable());
        NOVA_CHECK_FALSE(t.columns()[0].isNullable());
        NOVA_CHECK_TRUE(t.columns()[0].isPrimary());
        NOVA_CHECK_TRUE(t.columns()[0].isAutoIncrement());
        NOVA_CHECK_TRUE(t.columns()[2].isUnique());
        NOVA_CHECK_TRUE(t.columns()[3].hasDefault());
        NOVA_CHECK_EQ(t.columns()[3].defaultValue().toInt(), 18);
        NOVA_CHECK_STR_EQ(t.columns()[5].type(), "DECIMAL(10, 2)");
        NOVA_CHECK_FALSE(t.columns()[2].hasDefault());
        NOVA_CHECK_STR_EQ(t.name(), "users");
        NOVA_CHECK_FALSE(t.isAlter());
        NOVA_CHECK_FALSE(t.isIfNotExists());
    }

    // ---- table-level constraints + indexes (SQL only) ----
    {
        nova::Table t("orders");
        t.ifNotExists();
        t.increments();
        t.integer("user_id");
        t.string("code").index();
        t.integer("a").nullable();
        t.integer("b").nullable();
        t.primary({"user_id", "code"});
        t.unique({"a", "b"});
        t.index({"a"});
        t.foreign("user_id", "users");

        const std::vector<std::string> stmts = t.statements();
        NOVA_CHECK(stmts.size() >= 4u);
        NOVA_CHECK(stmts[0].find("CREATE TABLE IF NOT EXISTS \"orders\"") != std::string::npos);
        NOVA_CHECK(stmts[0].find("PRIMARY KEY (\"user_id\", \"code\")") != std::string::npos);
        NOVA_CHECK(stmts[0].find("UNIQUE (\"a\", \"b\")") != std::string::npos);
        NOVA_CHECK(stmts[0].find("FOREIGN KEY (\"user_id\") REFERENCES \"users\" (\"id\")")
                   != std::string::npos);

        const std::string sql = t.toSql();
        NOVA_CHECK(sql.find("CREATE INDEX IF NOT EXISTS \"orders_code_index\" ON \"orders\" (\"code\")")
                   != std::string::npos);
        NOVA_CHECK(sql.find("CREATE UNIQUE INDEX IF NOT EXISTS \"orders_a_b_unique\"")
                   != std::string::npos);
        NOVA_CHECK(sql.find("CREATE INDEX IF NOT EXISTS \"orders_a_index\"") != std::string::npos);
        NOVA_CHECK_TRUE(t.isIfNotExists());
    }

    // ---- literals ----
    {
        NOVA_CHECK_STR_EQ(nova::Schema::literal(nova::Value(42)), "42");
        NOVA_CHECK_STR_EQ(nova::Schema::literal(nova::Value(nullptr)), "NULL");
        NOVA_CHECK_STR_EQ(nova::Schema::literal(nova::Value("Ram")), "'Ram'");
        NOVA_CHECK_STR_EQ(nova::Schema::literal(nova::Value("O'Brien")), "'O''Brien'");
        NOVA_CHECK_STR_EQ(nova::Schema::literal(nova::Value(true)), "1");
        NOVA_CHECK_STR_EQ(nova::Schema::literal(nova::Value(2.5)), "2.5");
    }

    // ---- errors: galat naam, khaali blueprint, alter me na-chalne wali cheezein ----
    {
        NOVA_CHECK_THROWS(nova::Table("bad name"));
        NOVA_CHECK_THROWS(nova::Table("1users"));
        NOVA_CHECK_THROWS(nova::Table(""));
        NOVA_CHECK_THROWS(nova::Table("users; DROP TABLE x"));
        NOVA_CHECK_THROWS(nova::Table("users").integer("bad col"));
        NOVA_CHECK_THROWS(nova::Table("users").string("name", 0));
        NOVA_CHECK_THROWS(nova::Table("users").decimal("amount", 2, 5));
        NOVA_CHECK_THROWS(nova::Table("users").raw("x", ""));
        NOVA_CHECK_THROWS(nova::Table("users").primary({}));
        NOVA_CHECK_THROWS(nova::Table("users").unique({}));
        NOVA_CHECK_THROWS(nova::Table("users").index({}));
        NOVA_CHECK_THROWS(nova::Table("users").statements());          // koi column nahi
        NOVA_CHECK_THROWS(nova::Table("users", true).createSql());     // alter par createSql nahi

        nova::Table alter("users", true);
        alter.increments();                                            // PK alter me nahi
        NOVA_CHECK_THROWS(alter.statements());

        nova::Table alterFk("users", true);
        alterFk.foreign("team_id", "teams");
        NOVA_CHECK_THROWS(alterFk.statements());

        nova::Table alterPrimary("users", true);
        alterPrimary.primary({"a", "b"});
        NOVA_CHECK_THROWS(alterPrimary.statements());

        nova::Table alterNotNull("users", true);
        alterNotNull.string("nick").nullable(false);                   // NOT NULL bina default
        NOVA_CHECK_THROWS(alterNotNull.statements());

        nova::Table badFk("users");
        badFk.integer("team_id");
        NOVA_CHECK_THROWS(badFk.foreign("team_id", "bad table"));
    }

    // ============================================================
    //  B. Asli SQLite par
    // ============================================================
    nova::Connection db;
    db.open(":memory:");

    // ---- create + hasTable / hasColumn / columns / tables ----
    nova::Schema::create(db, "users", [](nova::Table& t) {
        t.increments();
        t.string("name", 100).nullable(false);
        t.string("email").unique();
        t.integer("age").defaultTo(18);
        t.boolean("active").defaultTo(true);
        t.decimal("balance", 10, 2).defaultTo(0.0);
        t.text("bio").nullable();
        t.timestamp("created_at").nullable();
        t.json("meta").nullable();
        t.blob("avatar").nullable();
        t.floatType("ratio").nullable();
        t.doubleType("score").nullable();
        t.datetime("seen_at").nullable();
        t.bigInteger("big").nullable();
        t.integer("team_id").nullable();
    });

    NOVA_CHECK_TRUE(nova::Schema::hasTable(db, "users"));
    NOVA_CHECK_FALSE(nova::Schema::hasTable(db, "teams"));
    NOVA_CHECK_TRUE(nova::Schema::hasColumn(db, "users", "name"));
    NOVA_CHECK_TRUE(nova::Schema::hasColumn(db, "users", "id"));
    NOVA_CHECK_FALSE(nova::Schema::hasColumn(db, "users", "nope"));
    NOVA_CHECK_FALSE(nova::Schema::hasColumn(db, "nope", "id"));
    NOVA_CHECK_EQ(nova::Schema::columns(db, "users").size(), 15u);
    NOVA_CHECK_STR_EQ(nova::Schema::columns(db, "users")[1], "name");
    NOVA_CHECK_EQ(nova::Schema::tables(db).size(), 1u);

    // ---- insert: defaults, NOT NULL, UNIQUE, autoincrement ----
    db.query("INSERT INTO users (name, email) VALUES (?, ?)", {"Ram", "ram@example.com"});
    NOVA_CHECK_EQ(db.lastInsertId(), 1);
    db.query("INSERT INTO users (name, email) VALUES (?, ?)", {"Sita", "sita@example.com"});
    NOVA_CHECK_EQ(db.lastInsertId(), 2);

    auto rs = db.query("SELECT age, active, balance, bio FROM users WHERE id = 1");
    NOVA_CHECK_EQ(rs.rowCount(), 1u);
    NOVA_CHECK_EQ(rs.row(0).getInt("age"), 18);
    NOVA_CHECK_EQ(rs.row(0).getInt("active"), 1);
    NOVA_CHECK_NEAR(rs.row(0).getDouble("balance"), 0.0, 1e-9);
    NOVA_CHECK_TRUE(rs.row(0).isNull("bio"));

    NOVA_CHECK_THROWS(db.query("INSERT INTO users (name, email) VALUES (?, ?)", {"X", "ram@example.com"}));
    NOVA_CHECK_THROWS(db.query("INSERT INTO users (email) VALUES (?)", {"x@example.com"}));
    NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM users").row(0).getInt("c"), 2);

    // ---- unique index bhi SQLite me lagta hai (email) ----
    auto idx = db.query("SELECT name FROM sqlite_master WHERE type = 'index' AND tbl_name = ?", {"users"});
    NOVA_CHECK_TRUE(idx.rowCount() >= 1u);

    // ---- create with indexes + table-level unique/foreign ----
    nova::Schema::create(db, "teams", [](nova::Table& t) {
        t.increments();
        t.string("title", 60).unique();
        t.string("slug", 60).index();
    });
    nova::Schema::create(db, "members", [](nova::Table& t) {
        t.increments();
        t.integer("team_id");
        t.string("email");
        t.unique({"team_id", "email"});
        t.foreign("team_id", "teams");
    });
    NOVA_CHECK_TRUE(nova::Schema::hasTable(db, "teams"));
    NOVA_CHECK_TRUE(nova::Schema::hasTable(db, "members"));

    db.query("INSERT INTO teams (title, slug) VALUES (?, ?)", {"Core", "core"});
    const long long teamId = db.lastInsertId();
    NOVA_CHECK_EQ(teamId, 1);
    db.query("INSERT INTO members (team_id, email) VALUES (?, ?)", {teamId, "a@b.com"});
    NOVA_CHECK_THROWS(db.query("INSERT INTO members (team_id, email) VALUES (?, ?)", {teamId, "a@b.com"}));
    NOVA_CHECK_THROWS(db.query("INSERT INTO teams (title, slug) VALUES (?, ?)", {"Core", "core2"}));

    const auto teamIdx = db.query("SELECT name FROM sqlite_master WHERE type = 'index' AND name = ?",
                                  {"members_team_id_email_unique"});
    NOVA_CHECK_EQ(teamIdx.rowCount(), 1u);
    const auto slugIdx = db.query("SELECT name FROM sqlite_master WHERE type = 'index' AND name = ?",
                                  {"teams_slug_index"});
    NOVA_CHECK_EQ(slugIdx.rowCount(), 1u);

    // ---- ifNotExists: dobara create par error nahi ----
    {
        const auto again = [&]() {
            nova::Schema::create(db, "teams", [](nova::Table& t) { t.increments(); });
        };
        NOVA_CHECK_THROWS(again());
    }
    nova::Schema::create(db, "teams", [](nova::Table& t) {
        t.ifNotExists();
        t.increments();
    });
    NOVA_CHECK_EQ(nova::Schema::tables(db).size(), 3u);

    // ---- ALTER: column add ----
    nova::Schema::table(db, "users", [](nova::Table& t) {
        t.string("nickname", 40).nullable();
        t.integer("points").defaultTo(0);
        t.boolean("verified").defaultTo(false);
    });
    NOVA_CHECK_TRUE(nova::Schema::hasColumn(db, "users", "nickname"));
    NOVA_CHECK_TRUE(nova::Schema::hasColumn(db, "users", "points"));
    NOVA_CHECK_EQ(nova::Schema::columns(db, "users").size(), 18u);

    auto after = db.query("SELECT points, verified, nickname FROM users WHERE id = 1");
    NOVA_CHECK_EQ(after.row(0).getInt("points"), 0);
    NOVA_CHECK_EQ(after.row(0).getInt("verified"), 0);
    NOVA_CHECK_TRUE(after.row(0).isNull("nickname"));

    db.query("UPDATE users SET points = ?, nickname = ? WHERE id = ?", {50, "rammy", 1});
    auto updated = db.query("SELECT points, nickname FROM users WHERE id = 1");
    NOVA_CHECK_EQ(updated.row(0).getInt("points"), 50);
    NOVA_CHECK_STR_EQ(updated.row(0).getString("nickname"), "rammy");

    // ---- ALTER: unique index + normal index + rename column + drop column ----
    nova::Schema::table(db, "users", [](nova::Table& t) {
        t.string("code", 20).unique();
        t.string("city", 30).nullable().index();
        t.renameColumn("nickname", "handle");
    });
    NOVA_CHECK_TRUE(nova::Schema::hasColumn(db, "users", "code"));
    NOVA_CHECK_TRUE(nova::Schema::hasColumn(db, "users", "handle"));
    NOVA_CHECK_FALSE(nova::Schema::hasColumn(db, "users", "nickname"));
    const auto uniq = db.query("SELECT name FROM sqlite_master WHERE type = 'index' AND name = ?",
                               {"users_code_unique"});
    NOVA_CHECK_EQ(uniq.rowCount(), 1u);
    const auto cityIdx = db.query("SELECT name FROM sqlite_master WHERE type = 'index' AND name = ?",
                                  {"users_city_index"});
    NOVA_CHECK_EQ(cityIdx.rowCount(), 1u);

    db.query("UPDATE users SET code = ? WHERE id = ?", {"U1", 1});
    NOVA_CHECK_THROWS(db.query("UPDATE users SET code = ? WHERE id = ?", {"U1", 2}));

    nova::Schema::table(db, "users", [](nova::Table& t) {
        t.dropColumn("bio");
        t.dropColumn("avatar");
    });
    NOVA_CHECK_FALSE(nova::Schema::hasColumn(db, "users", "bio"));
    NOVA_CHECK_FALSE(nova::Schema::hasColumn(db, "users", "avatar"));
    NOVA_CHECK_EQ(nova::Schema::columns(db, "users").size(), 18u);

    // ---- alter ka na-chalne wala: SQLite error DbError bankar aata hai ----
    {
        const auto badAlter = [&]() {
            nova::Schema::table(db, "users", [](nova::Table& t) { t.dropColumn("no_such_column"); });
        };
        NOVA_CHECK_THROWS(badAlter());
    }

    // ---- rename table + drop ----
    nova::Schema::rename(db, "users", "people");
    NOVA_CHECK_FALSE(nova::Schema::hasTable(db, "users"));
    NOVA_CHECK_TRUE(nova::Schema::hasTable(db, "people"));
    NOVA_CHECK_EQ(db.query("SELECT COUNT(*) AS c FROM people").row(0).getInt("c"), 2);
    NOVA_CHECK_TRUE(nova::Schema::hasColumn(db, "people", "code"));

    nova::Schema::drop(db, "people");
    NOVA_CHECK_FALSE(nova::Schema::hasTable(db, "people"));
    NOVA_CHECK_THROWS(nova::Schema::drop(db, "people"));          // dusri baar -> error

    nova::Schema::dropIfExists(db, "people");                     // chup-chaap
    nova::Schema::dropIfExists(db, "members");
    NOVA_CHECK_FALSE(nova::Schema::hasTable(db, "members"));
    NOVA_CHECK_EQ(nova::Schema::tables(db).size(), 1u);           // sirf teams bachi

    // ---- galat identifier -> nova::DbError ----
    NOVA_CHECK_THROWS(nova::Schema::drop(db, "bad name"));
    NOVA_CHECK_THROWS(nova::Schema::hasTable(db, ""));
    NOVA_CHECK_THROWS(nova::Schema::rename(db, "teams", "bad name"));
    NOVA_CHECK_THROWS(nova::Schema::columns(db, "x; DROP TABLE teams"));
    NOVA_CHECK_THROWS(nova::Schema::createSql(nova::Table("bad name")));
}
NOVA_TEST_END()
