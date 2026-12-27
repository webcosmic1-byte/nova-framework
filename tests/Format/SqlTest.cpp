// ============================================================
//  nova::Sql self-check
// ============================================================

#include <nova/Format.hpp>
#include <nova/Test.hpp>

#include <string>

using namespace nova;

NOVA_TEST_MAIN("nova::Sql")

    // ---- tokenize ----
    {
        const auto tokens = Sql::tokenize("SELECT id, name FROM users WHERE age > 18;");
        NOVA_CHECK_EQ(tokens.size(), 10u);
        NOVA_CHECK_STR_EQ(tokens[0], "SELECT");
        NOVA_CHECK_STR_EQ(tokens.back(), "18");
    }

    // ---- SELECT ----
    {
        const auto q = Sql::parseSelect(
            "SELECT id, name AS n FROM users WHERE age > 18 AND city = 'Delhi' ORDER BY id DESC LIMIT 10 OFFSET 5");
        NOVA_CHECK_EQ(q.columns.size(), 2u);
        NOVA_CHECK_STR_EQ(q.columns[0].name, "id");
        NOVA_CHECK_STR_EQ(q.columns[1].name, "name");
        NOVA_CHECK_STR_EQ(q.columns[1].alias, "n");
        NOVA_CHECK_STR_EQ(q.table, "users");
        NOVA_CHECK_EQ(q.where.size(), 2u);
        NOVA_CHECK_STR_EQ(q.where[0].column, "age");
        NOVA_CHECK_STR_EQ(q.where[0].op, ">");
        NOVA_CHECK_STR_EQ(q.where[0].value, "18");
        NOVA_CHECK_STR_EQ(q.where[1].value, "Delhi");     // quotes hat gaye
        NOVA_CHECK_STR_EQ(q.orderBy, "id");
        NOVA_CHECK_TRUE(q.descending);
        NOVA_CHECK_EQ(q.limit, 10);
        NOVA_CHECK_EQ(q.offset, 5);
    }
    {
        const auto q = Sql::parseSelect("select * from users");
        NOVA_CHECK_EQ(q.columns.size(), 1u);
        NOVA_CHECK_STR_EQ(q.columns[0].name, "*");
        NOVA_CHECK_EQ(q.where.size(), 0u);
        NOVA_CHECK_EQ(q.limit, -1);
    }

    // ---- INSERT ----
    {
        const auto ins = Sql::parseInsert("INSERT INTO users (name, age) VALUES ('Ram', 20), ('Sita', 21)");
        NOVA_CHECK_STR_EQ(ins.table, "users");
        NOVA_CHECK_EQ(ins.columns.size(), 2u);
        NOVA_CHECK_EQ(ins.values.size(), 2u);
        NOVA_CHECK_STR_EQ(ins.values[0][0], "Ram");
        NOVA_CHECK_STR_EQ(ins.values[1][1], "21");
    }

    // ---- UPDATE ----
    {
        const auto upd = Sql::parseUpdate("UPDATE users SET name = 'Sita', age = 22 WHERE id = 1");
        NOVA_CHECK_STR_EQ(upd.table, "users");
        NOVA_CHECK_EQ(upd.assignments.size(), 2u);
        NOVA_CHECK_STR_EQ(upd.assignments[0].first, "name");
        NOVA_CHECK_STR_EQ(upd.assignments[0].second, "Sita");
        NOVA_CHECK_EQ(upd.where.size(), 1u);
        NOVA_CHECK_STR_EQ(upd.where[0].value, "1");
    }

    // ---- DELETE ----
    {
        const auto del = Sql::parseDelete("DELETE FROM users WHERE id = 1");
        NOVA_CHECK_STR_EQ(del.table, "users");
        NOVA_CHECK_EQ(del.where.size(), 1u);
    }

    // ---- escaped string + quote ----
    {
        const auto q = Sql::parseSelect("SELECT name FROM t WHERE name = 'O''Brien'");
        NOVA_CHECK_STR_EQ(q.where[0].value, "O'Brien");
    }
    NOVA_CHECK_STR_EQ(Sql::quote("user name"), "`user name`");
    NOVA_CHECK_STR_EQ(Sql::escape("O'Brien"), "O''Brien");

    // ---- galat SQL ----
    NOVA_CHECK_THROWS(Sql::parseSelect("SELECT FROM"));
    NOVA_CHECK_THROWS(Sql::parseSelect("SELEC id FROM t"));
    NOVA_CHECK_THROWS(Sql::parseSelect("SELECT id FROM t WHERE a ~ 1"));
    NOVA_CHECK_THROWS(Sql::parseInsert("INSERT users VALUES (1)"));
    NOVA_CHECK_THROWS(Sql::parseDelete("DELETE users"));

NOVA_TEST_END()
