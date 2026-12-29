// ============================================================
//  QueryBuilder tests — SQL generation (bina DB), bindings, aur
//  asli SQLite par execution (select/insert/update/delete/count/exists)
//
//  Har test ":memory:" par chalta hai — koi fixed path nahi.
// ============================================================

#include <nova/Database.hpp>
#include <nova/Test.hpp>

#include <string>
#include <vector>

namespace {

void seed(nova::Connection& db)
{
    db.exec("CREATE TABLE users ("
            "id INTEGER PRIMARY KEY, "
            "name TEXT NOT NULL, "
            "age INTEGER, "
            "city TEXT, "
            "score REAL)");
    db.exec("CREATE TABLE orders ("
            "id INTEGER PRIMARY KEY, "
            "user_id INTEGER, "
            "total REAL)");

    db.query("INSERT INTO users (name, age, city, score) VALUES (?, ?, ?, ?)", {"Ram", 30, "Delhi", 88.5});
    db.query("INSERT INTO users (name, age, city, score) VALUES (?, ?, ?, ?)", {"Sita", 25, "Mumbai", 91.0});
    db.query("INSERT INTO users (name, age, city, score) VALUES (?, ?, ?, ?)", {"Shyam", 17, nullptr, nullptr});
    db.query("INSERT INTO users (name, age, city, score) VALUES (?, ?, ?, ?)", {"Geeta", 40, "Delhi", 75.0});

    db.query("INSERT INTO orders (user_id, total) VALUES (?, ?)", {1, 250.0});
    db.query("INSERT INTO orders (user_id, total) VALUES (?, ?)", {1, 100.0});
    db.query("INSERT INTO orders (user_id, total) VALUES (?, ?)", {2, 500.0});
}

} // namespace

NOVA_TEST_MAIN("nova::QueryBuilder (SQL + execution)")
{
    // ---- 1. standalone: SELECT SQL + bindings (koi DB nahi) ----
    {
        nova::QueryBuilder qb;
        qb.table("users").select("id", "name").where("age", ">=", 18).orderBy("name").limit(10);
        NOVA_CHECK_STR_EQ(qb.toSql(), "SELECT id, name FROM users WHERE (age >= ?) ORDER BY name ASC LIMIT 10");
        NOVA_CHECK_EQ(qb.bindings().size(), 1u);
        NOVA_CHECK_EQ(qb.bindings()[0].toInt(), 18);
    }

    // ---- 2. default select "*", where(col, value) -> "=" ----
    {
        nova::QueryBuilder qb;
        qb.table("users").where("name", "Ram");
        NOVA_CHECK_STR_EQ(qb.toSql(), "SELECT * FROM users WHERE (name = ?)");
        NOVA_CHECK_EQ(qb.bindings().size(), 1u);
        NOVA_CHECK_STR_EQ(qb.bindings()[0].toText(), "Ram");
    }

    // ---- 3. orWhere / multiple wheres ka order aur connector ----
    {
        nova::QueryBuilder qb;
        qb.table("users").where("age", ">", 18).where("city", "Delhi").orWhere("age", "<", 5);
        NOVA_CHECK_STR_EQ(qb.toSql(),
                          "SELECT * FROM users WHERE (age > ?) AND (city = ?) OR (age < ?)");
        NOVA_CHECK_EQ(qb.bindings().size(), 3u);
        NOVA_CHECK_EQ(qb.bindings()[0].toInt(), 18);
        NOVA_CHECK_STR_EQ(qb.bindings()[1].toText(), "Delhi");
        NOVA_CHECK_EQ(qb.bindings()[2].toInt(), 5);
    }

    // ---- 4. whereIn / whereNotIn / whereNull / whereNotNull ----
    {
        nova::QueryBuilder qb;
        qb.table("users").whereIn("id", {nova::Value(1), nova::Value(2), nova::Value(3)});
        NOVA_CHECK_STR_EQ(qb.toSql(), "SELECT * FROM users WHERE (id IN (?, ?, ?))");
        NOVA_CHECK_EQ(qb.bindings().size(), 3u);

        nova::QueryBuilder emptyIn;
        emptyIn.table("users").whereIn("id", {});
        NOVA_CHECK_STR_EQ(emptyIn.toSql(), "SELECT * FROM users WHERE (1 = 0)");
        NOVA_CHECK_EQ(emptyIn.bindings().size(), 0u);

        nova::QueryBuilder notIn;
        notIn.table("users").whereNotIn("id", {nova::Value(1)});
        NOVA_CHECK_STR_EQ(notIn.toSql(), "SELECT * FROM users WHERE (id NOT IN (?))");

        nova::QueryBuilder emptyNotIn;
        emptyNotIn.table("users").whereNotIn("id", {});
        NOVA_CHECK_STR_EQ(emptyNotIn.toSql(), "SELECT * FROM users WHERE (1 = 1)");

        nova::QueryBuilder nulls;
        nulls.table("users").whereNull("city").whereNotNull("name");
        NOVA_CHECK_STR_EQ(nulls.toSql(), "SELECT * FROM users WHERE (city IS NULL) AND (name IS NOT NULL)");
        NOVA_CHECK_EQ(nulls.bindings().size(), 0u);

        nova::QueryBuilder orNull;
        orNull.table("users").where("id", 1).orWhereNull("city");
        NOVA_CHECK_STR_EQ(orNull.toSql(), "SELECT * FROM users WHERE (id = ?) OR (city IS NULL)");
    }

    // ---- 5. whereRaw / orWhereRaw parens ke saath ----
    {
        nova::QueryBuilder qb;
        qb.table("users").where("id", 1).whereRaw("age > ? OR score > ?", {nova::Value(18), nova::Value(90.0)});
        NOVA_CHECK_STR_EQ(qb.toSql(),
                          "SELECT * FROM users WHERE (id = ?) AND (age > ? OR score > ?)");
        NOVA_CHECK_EQ(qb.bindings().size(), 3u);
        NOVA_CHECK_NEAR(qb.bindings()[2].toDouble(), 90.0, 1e-9);

        nova::QueryBuilder orRaw;
        orRaw.table("users").where("id", 1).orWhereRaw("age > ?", {nova::Value(60)});
        NOVA_CHECK_STR_EQ(orRaw.toSql(), "SELECT * FROM users WHERE (id = ?) OR (age > ?)");
    }

    // ---- 6. joins ----
    {
        nova::QueryBuilder qb;
        qb.table("users").select("users.name", "orders.total").join("orders", "users.id", "=", "orders.user_id");
        NOVA_CHECK_STR_EQ(qb.toSql(),
                          "SELECT users.name, orders.total FROM users INNER JOIN orders ON users.id = orders.user_id");

        nova::QueryBuilder left;
        left.table("users").leftJoin("orders", "users.id", "=", "orders.user_id").whereNull("orders.id");
        NOVA_CHECK_STR_EQ(left.toSql(),
                          "SELECT * FROM users LEFT JOIN orders ON users.id = orders.user_id "
                          "WHERE (orders.id IS NULL)");
    }

    // ---- 7. groupBy / having / distinct / orderBy / limit / offset ----
    {
        nova::QueryBuilder qb;
        qb.table("users").select("city").groupBy("city").havingRaw("COUNT(*) > ?", {nova::Value(1)});
        NOVA_CHECK_STR_EQ(qb.toSql(),
                          "SELECT city FROM users GROUP BY city HAVING (COUNT(*) > ?)");
        NOVA_CHECK_EQ(qb.bindings().size(), 1u);

        nova::QueryBuilder havingCol;
        havingCol.table("users").select("city").groupBy("city").having("city", "Delhi");
        NOVA_CHECK_STR_EQ(havingCol.toSql(),
                          "SELECT city FROM users GROUP BY city HAVING (city = ?)");

        nova::QueryBuilder dist;
        dist.table("users").distinct().select("city").orderBy("city", nova::QueryBuilder::Order::Desc);
        NOVA_CHECK_STR_EQ(dist.toSql(), "SELECT DISTINCT city FROM users ORDER BY city DESC");

        nova::QueryBuilder off;
        off.table("users").offset(5);
        NOVA_CHECK_STR_EQ(off.toSql(), "SELECT * FROM users LIMIT -1 OFFSET 5");

        nova::QueryBuilder both;
        both.table("users").limit(3).offset(2);
        NOVA_CHECK_STR_EQ(both.toSql(), "SELECT * FROM users LIMIT 3 OFFSET 2");

        nova::QueryBuilder multi;
        multi.table("users").groupBy({"city", "age"}).orderBy("city", "desc").orderByDesc("age");
        NOVA_CHECK_STR_EQ(multi.toSql(), "SELECT * FROM users GROUP BY city, age ORDER BY city DESC, age DESC");
    }

    // ---- 8. INSERT / UPDATE / DELETE ka SQL (build-only, bina DB) ----
    {
        nova::QueryBuilder ins;
        ins.table("users").setInsert(nova::QueryRow{{"name", "Ram"}, {"age", 30}});
        NOVA_CHECK_STR_EQ(ins.toSql(), "INSERT INTO users (name, age) VALUES (?, ?)");
        NOVA_CHECK_EQ(ins.bindings().size(), 2u);
        NOVA_CHECK_STR_EQ(ins.bindings()[0].toText(), "Ram");
        NOVA_CHECK_EQ(ins.bindings()[1].toInt(), 30);

        nova::QueryBuilder multi;
        multi.table("users").setInsertRows({nova::QueryRow{{"name", "A"}, {"age", 1}},
                                            nova::QueryRow{{"name", "B"}, {"age", 2}}});
        NOVA_CHECK_STR_EQ(multi.toSql(), "INSERT INTO users (name, age) VALUES (?, ?), (?, ?)");
        NOVA_CHECK_EQ(multi.bindings().size(), 4u);

        nova::QueryBuilder upd;
        upd.table("users").setValues(nova::QueryRow{{"name", "Sita"}, {"age", 26}}).where("id", 1);
        NOVA_CHECK_STR_EQ(upd.toSql(), "UPDATE users SET name = ?, age = ? WHERE (id = ?)");
        NOVA_CHECK_EQ(upd.bindings().size(), 3u);

        nova::QueryBuilder del;
        del.table("users").setDelete().where("age", "<", 18);
        NOVA_CHECK_STR_EQ(del.toSql(), "DELETE FROM users WHERE (age < ?)");
        NOVA_CHECK_EQ(del.bindings().size(), 1u);

        nova::QueryBuilder raw;
        raw.raw("SELECT name FROM users WHERE age > ?", {nova::Value(18)});
        NOVA_CHECK_STR_EQ(raw.toSql(), "SELECT name FROM users WHERE age > ?");
        NOVA_CHECK_EQ(raw.bindings().size(), 1u);
    }

    // ---- 9. injection: value SQL string me kabhi nahi jaati ----
    {
        const std::string evil = "x'); DROP TABLE users; --";
        nova::QueryBuilder qb;
        qb.table("users").where("name", evil);
        NOVA_CHECK_STR_EQ(qb.toSql(), "SELECT * FROM users WHERE (name = ?)");
        NOVA_CHECK_TRUE(qb.toSql().find("DROP") == std::string::npos);
        NOVA_CHECK_TRUE(qb.toSql().find(evil) == std::string::npos);
        NOVA_CHECK_STR_EQ(qb.bindings()[0].toText(), evil);

        nova::QueryBuilder ins;
        ins.table("users").setInsert(nova::QueryRow{{"name", evil}, {"age", 1}});
        NOVA_CHECK_TRUE(ins.toSql().find("DROP") == std::string::npos);
        NOVA_CHECK_STR_EQ(ins.bindings()[0].toText(), evil);
    }

    // ---- 10. galat identifier / operator / direction -> DbError ----
    {
        nova::QueryBuilder qb;
        NOVA_CHECK_THROWS(qb.table("users; DROP TABLE users"));
        NOVA_CHECK_THROWS(qb.table(""));
        NOVA_CHECK_THROWS(qb.table("users").where("name; DROP TABLE users", "x"));
        NOVA_CHECK_THROWS(qb.table("users").where("name", "LIKE; DROP", "x"));
        NOVA_CHECK_THROWS(qb.table("users").where("name", "==", "x"));
        NOVA_CHECK_THROWS(qb.table("users").orderBy("name", "sideways"));
        NOVA_CHECK_THROWS(qb.table("users").select("name; DROP TABLE users"));
        NOVA_CHECK_THROWS(qb.table("users").join("orders; --", "a", "=", "b"));
        NOVA_CHECK_THROWS(qb.table("users").whereRaw(""));
        NOVA_CHECK_THROWS(qb.table("users").groupBy("city; DROP"));
        NOVA_CHECK_THROWS(qb.table("users").limit(1).offset(1).raw(""));
    }

    // ---- 11. build errors: table nahi diya, khaali row, mismatch ----
    {
        nova::QueryBuilder noTable;
        NOVA_CHECK_THROWS(noTable.toSql());
        NOVA_CHECK_THROWS(noTable.bindings());

        nova::QueryBuilder emptyInsert;
        emptyInsert.table("users").setInsert(nova::QueryRow{});
        NOVA_CHECK_THROWS(emptyInsert.toSql());

        nova::QueryBuilder mismatch;
        mismatch.table("users").setInsertRows({nova::QueryRow{{"name", "A"}, {"age", 1}},
                                               nova::QueryRow{{"name", "B"}}});
        NOVA_CHECK_THROWS(mismatch.toSql());

        nova::QueryBuilder orderDiff;
        orderDiff.table("users").setInsertRows({nova::QueryRow{{"name", "A"}, {"age", 1}},
                                                nova::QueryRow{{"age", 2}, {"name", "B"}}});
        NOVA_CHECK_THROWS(orderDiff.toSql());

        nova::QueryBuilder emptyUpdate;
        emptyUpdate.table("users").setValues(nova::QueryRow{}).where("id", 1);
        NOVA_CHECK_THROWS(emptyUpdate.toSql());
    }

    // ---- 12. standalone builder execute nahi kar sakta ----
    {
        nova::QueryBuilder qb;
        qb.table("users").where("id", 1);
        NOVA_CHECK_THROWS(qb.get());
        NOVA_CHECK_THROWS(qb.first());
        NOVA_CHECK_THROWS(qb.count());
        NOVA_CHECK_THROWS(qb.exists());
        NOVA_CHECK_THROWS(qb.insert(nova::QueryRow{{"name", "x"}}));
        NOVA_CHECK_THROWS(qb.update(nova::QueryRow{{"name", "x"}}));
        NOVA_CHECK_THROWS(qb.remove());
    }

    // ---- 13. asli SQLite: get() / first() / count() / exists() ----
    {
        nova::Connection db;
        db.open(":memory:");
        seed(db);

        auto rs = db.table("users").select("id", "name").where("age", ">=", 18).orderBy("name").get();
        NOVA_CHECK_EQ(rs.rowCount(), 3u);
        NOVA_CHECK_STR_EQ(rs.row(0).getString("name"), "Geeta");
        NOVA_CHECK_STR_EQ(rs.row(1).getString("name"), "Ram");
        NOVA_CHECK_STR_EQ(rs.row(2).getString("name"), "Sita");
        NOVA_CHECK_EQ(rs.row(1).getInt("id"), 1);

        auto first = db.table("users").where("city", "Delhi").orderBy("age").first();
        NOVA_CHECK_EQ(first.rowCount(), 1u);
        NOVA_CHECK_STR_EQ(first.row(0).getString("name"), "Ram");

        auto none = db.table("users").where("name", "KoiNahi").first();
        NOVA_CHECK_TRUE(none.empty());

        NOVA_CHECK_EQ(db.table("users").count(), 4);
        NOVA_CHECK_EQ(db.table("users").where("age", ">=", 18).count(), 3);
        NOVA_CHECK_EQ(db.table("users").where("age", "<", 18).count(), 1);
        NOVA_CHECK_EQ(db.table("users").where("name", "KoiNahi").count(), 0);

        NOVA_CHECK_TRUE(db.table("users").where("city", "Delhi").exists());
        NOVA_CHECK_FALSE(db.table("users").where("city", "Chennai").exists());
        NOVA_CHECK_TRUE(db.table("users").whereNull("city").exists());
        NOVA_CHECK_FALSE(db.table("users").whereNotNull("city").exists() &&
                         db.table("users").whereNull("city").exists() &&
                         db.table("users").where("id", 999).exists());

        // whereIn / orWhere / whereRaw
        std::vector<nova::Value> ids;
        ids.push_back(nova::Value(1));
        ids.push_back(nova::Value(4));
        NOVA_CHECK_EQ(db.table("users").whereIn("id", ids).count(), 2);

        auto either = db.table("users").where("city", "Delhi").orWhere("city", "Mumbai").orderBy("id").get();
        NOVA_CHECK_EQ(either.rowCount(), 3u);

        auto rawRs = db.table("users").whereRaw("age > ? OR score > ?", {nova::Value(35), nova::Value(90.0)}).get();
        NOVA_CHECK_EQ(rawRs.rowCount(), 2u);

        // whereNotIn / whereNotNull
        std::vector<nova::Value> notIds;
        notIds.push_back(nova::Value(1));
        NOVA_CHECK_EQ(db.table("users").whereNotIn("id", notIds).count(), 3);
        NOVA_CHECK_EQ(db.table("users").whereNotNull("city").count(), 3);

        // groupBy + having
        auto grouped = db.table("users").select("city").whereNotNull("city").groupBy("city").havingRaw(
            "COUNT(*) >= ?", {nova::Value(2)}).get();
        NOVA_CHECK_EQ(grouped.rowCount(), 1u);
        NOVA_CHECK_STR_EQ(grouped.row(0).getString("city"), "Delhi");
        NOVA_CHECK_EQ(db.table("users").whereNotNull("city").groupBy("city").count(), 2);

        // distinct
        auto cities = db.table("users").distinct().select("city").whereNotNull("city").orderBy("city").get();
        NOVA_CHECK_EQ(cities.rowCount(), 2u);      // Delhi, Mumbai

        // limit / offset
        auto page = db.table("users").orderBy("id").limit(2).offset(1).get();
        NOVA_CHECK_EQ(page.rowCount(), 2u);
        NOVA_CHECK_EQ(page.row(0).getInt("id"), 2);
        NOVA_CHECK_EQ(page.row(1).getInt("id"), 3);

        auto onlyOffset = db.table("users").orderBy("id").offset(2).get();
        NOVA_CHECK_EQ(onlyOffset.rowCount(), 2u);
        NOVA_CHECK_EQ(onlyOffset.row(0).getInt("id"), 3);

        // join
        auto joined = db.table("users")
                          .select("users.name", "orders.total")
                          .join("orders", "users.id", "=", "orders.user_id")
                          .where("orders.total", ">", 200.0)
                          .orderBy("orders.total", nova::QueryBuilder::Order::Desc)
                          .get();
        NOVA_CHECK_EQ(joined.rowCount(), 2u);
        NOVA_CHECK_STR_EQ(joined.row(0).getString("name"), "Sita");
        NOVA_CHECK_NEAR(joined.row(0).getDouble("total"), 500.0, 1e-9);

        // leftJoin -> jinke order nahi, wo bhi aate hain
        auto leftRows = db.table("users").select("users.name", "orders.id").leftJoin(
            "orders", "users.id", "=", "orders.user_id").whereNull("orders.id").get();
        NOVA_CHECK_EQ(leftRows.rowCount(), 2u);

        // raw()
        auto rawQuery = db.table("users").raw("SELECT COUNT(*) AS c FROM users WHERE age > ?", {nova::Value(20)});
        NOVA_CHECK_EQ(rawQuery.get().row(0).getInt("c"), 3);
    }

    // ---- 14. insert: single (id) + multi-row (affected) ----
    {
        nova::Connection db;
        db.open(":memory:");
        seed(db);

        const long long id = db.table("users").insert(nova::QueryRow{{"name", "Mohan"}, {"age", 22}});
        NOVA_CHECK_EQ(id, 5);
        NOVA_CHECK_EQ(db.table("users").count(), 5);
        NOVA_CHECK_STR_EQ(db.table("users").where("id", id).first().row(0).getString("name"), "Mohan");

        const long long inserted = db.table("users").insertRows({nova::QueryRow{{"name", "A"}, {"age", 1}},
                                                                nova::QueryRow{{"name", "B"}, {"age", 2}}});
        NOVA_CHECK_EQ(inserted, 2);
        NOVA_CHECK_EQ(db.table("users").count(), 7);

        // injection-looking value insert: table zinda rehta hai
        const std::string evil = "x'); DROP TABLE users; --";
        const long long evilId = db.table("users").insert(nova::QueryRow{{"name", evil}, {"age", 5}});
        NOVA_CHECK_EQ(evilId, 8);
        NOVA_CHECK_STR_EQ(db.table("users").where("id", evilId).first().row(0).getString("name"), evil);
        NOVA_CHECK_EQ(db.table("users").count(), 8);
        // aur us value se query bhi bind hi hoti hai
        NOVA_CHECK_EQ(db.table("users").where("name", evil).count(), 1);
        NOVA_CHECK_STR_EQ(db.table("users").where("name", evil).toSql(), "SELECT * FROM users WHERE (name = ?)");
    }

    // ---- 15. update / delete: affected rows ----
    {
        nova::Connection db;
        db.open(":memory:");
        seed(db);

        const long long updated = db.table("users").where("city", "Delhi").update(nova::QueryRow{{"city", "Noida"}});
        NOVA_CHECK_EQ(updated, 2);
        NOVA_CHECK_EQ(db.table("users").where("city", "Noida").count(), 2);
        NOVA_CHECK_EQ(db.table("users").where("city", "Delhi").count(), 0);

        // multi-column update + orWhere
        const long long updated2 = db.table("users")
                                       .where("name", "Ram")
                                       .orWhere("name", "Sita")
                                       .update(nova::QueryRow{{"age", 50}, {"score", 99.5}});
        NOVA_CHECK_EQ(updated2, 2);
        NOVA_CHECK_EQ(db.table("users").where("age", 50).count(), 2);

        const long long removed = db.table("users").where("age", "<", 18).remove();
        NOVA_CHECK_EQ(removed, 1);
        NOVA_CHECK_EQ(db.table("users").count(), 3);

        // deleteRows() alias
        const long long removed2 = db.table("users").where("name", "Ram").deleteRows();
        NOVA_CHECK_EQ(removed2, 1);
        NOVA_CHECK_EQ(db.table("users").count(), 2);

        // update/remove bina where (poori table)
        NOVA_CHECK_EQ(db.table("users").remove(), 2);
        NOVA_CHECK_EQ(db.table("users").count(), 0);
    }

    // ---- 16. get()/first()/count() galat mode me -> DbError ----
    {
        nova::Connection db;
        db.open(":memory:");
        seed(db);

        auto ins = db.table("users");
        ins.setInsert(nova::QueryRow{{"name", "Z"}, {"age", 1}});
        NOVA_CHECK_THROWS(ins.get());
        NOVA_CHECK_THROWS(ins.first());
        NOVA_CHECK_THROWS(ins.count());
        NOVA_CHECK_THROWS(ins.exists());
        NOVA_CHECK_NO_THROW(ins.update(nova::QueryRow{{"name", "x"}}));   // where ke bina bhi chalta hai
    }

    // ---- 17. SQLite ka apna error QueryBuilder se aata hai ----
    {
        nova::Connection db;
        db.open(":memory:");
        db.exec("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT)");
        NOVA_CHECK_THROWS(db.table("t").insert(nova::QueryRow{{"nope", 1}}));   // no such column
        NOVA_CHECK_THROWS(db.table("missing_table").count());
        NOVA_CHECK_EQ(db.table("t").count(), 0);
    }

    NOVA_TEST_END()
}
