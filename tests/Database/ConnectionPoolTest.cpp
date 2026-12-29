// ============================================================
//  ConnectionPool tests — temp SQLite file par acquire/release,
//  reuse, reconnect, max size, closeAll, RAII handle
//
//  Har test nova::TempFile::uniquePath se naya path leta hai — koi
//  fixed path nahi.
// ============================================================

#include <nova/Database.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Test.hpp>

#include <cstdio>
#include <string>

NOVA_TEST_MAIN("nova::ConnectionPool (acquire / release / reconnect)")
{
    // ---- 1. khaali pool: kuch open nahi hota (lazy) ----
    {
        const std::string path = nova::TempFile::uniquePath("nova_pool") + ".db";
        nova::ConnectionPool pool(path, 3);
        NOVA_CHECK_EQ(pool.size(), 0u);
        NOVA_CHECK_EQ(pool.inUse(), 0u);
        NOVA_CHECK_EQ(pool.idle(), 0u);
        NOVA_CHECK_EQ(pool.maxSize(), 3u);
        NOVA_CHECK_STR_EQ(pool.path(), path);
        NOVA_CHECK_EQ(pool.totalAcquired(), 0u);
        NOVA_CHECK_EQ(pool.reconnects(), 0u);
        std::remove(path.c_str());
    }

    // ---- 2. galat arguments ----
    {
        NOVA_CHECK_THROWS(nova::ConnectionPool("", 2));
        nova::ConnectionPool zero(nova::TempFile::uniquePath("nova_pool") + ".db", 0);
        NOVA_CHECK_EQ(zero.maxSize(), 1u);   // 0 -> 1
    }

    // ---- 3. acquire -> use -> scope se release ----
    {
        const std::string path = nova::TempFile::uniquePath("nova_pool") + ".db";
        nova::ConnectionPool pool(path, 3);

        {
            auto handle = pool.acquire();
            NOVA_CHECK_TRUE(handle.valid());
            NOVA_CHECK_TRUE(static_cast<bool>(handle));
            NOVA_CHECK_TRUE(handle.connection().isOpen());
            NOVA_CHECK_EQ(pool.size(), 1u);
            NOVA_CHECK_EQ(pool.inUse(), 1u);
            NOVA_CHECK_EQ(pool.idle(), 0u);
            NOVA_CHECK_EQ(pool.totalAcquired(), 1u);

            handle->exec("CREATE TABLE items (id INTEGER PRIMARY KEY, name TEXT)");
            handle->query("INSERT INTO items (name) VALUES (?)", {"pen"});
            NOVA_CHECK_EQ(handle->query("SELECT COUNT(*) AS c FROM items").row(0).getInt("c"), 1);
        }
        NOVA_CHECK_EQ(pool.inUse(), 0u);
        NOVA_CHECK_EQ(pool.idle(), 1u);
        NOVA_CHECK_EQ(pool.size(), 1u);

        // wahi connection dobara milta hai (naya nahi banta)
        {
            auto again = pool.acquire();
            NOVA_CHECK_EQ(pool.size(), 1u);
            NOVA_CHECK_EQ(pool.totalAcquired(), 2u);
            NOVA_CHECK_EQ(again->query("SELECT COUNT(*) AS c FROM items").row(0).getInt("c"), 1);
        }
        NOVA_CHECK_EQ(pool.idle(), 1u);
        NOVA_CHECK_EQ(pool.reconnects(), 0u);   // koi reconnect nahi pada
        std::remove(path.c_str());
    }

    // ---- 4. max size: sab busy ho to DbError ----
    {
        const std::string path = nova::TempFile::uniquePath("nova_pool") + ".db";
        nova::ConnectionPool pool(path, 2);

        auto a = pool.acquire();
        auto b = pool.acquire();
        NOVA_CHECK_EQ(pool.size(), 2u);
        NOVA_CHECK_EQ(pool.inUse(), 2u);
        NOVA_CHECK_EQ(pool.idle(), 0u);
        NOVA_CHECK_THROWS(pool.acquire());       // pool thaka hua

        a.release();                             // ek wapas
        NOVA_CHECK_FALSE(a.valid());
        NOVA_CHECK_EQ(pool.inUse(), 1u);
        NOVA_CHECK_EQ(pool.idle(), 1u);
        NOVA_CHECK_EQ(pool.size(), 2u);

        auto c = pool.acquire();                 // ab mil jata hai
        NOVA_CHECK_TRUE(c.valid());
        NOVA_CHECK_EQ(pool.inUse(), 2u);
        NOVA_CHECK_EQ(pool.size(), 2u);
        NOVA_CHECK_THROWS(pool.acquire());

        // release(nullptr) safe hai
        NOVA_CHECK_NO_THROW(pool.release(nullptr));

        b.release();
        c.release();
        NOVA_CHECK_EQ(pool.inUse(), 0u);
        NOVA_CHECK_EQ(pool.idle(), 2u);
        std::remove(path.c_str());
    }

    // ---- 5. RAII handle: move, double release, default handle ----
    {
        const std::string path = nova::TempFile::uniquePath("nova_pool") + ".db";
        nova::ConnectionPool pool(path, 2);

        nova::PooledConnection empty;
        NOVA_CHECK_FALSE(empty.valid());
        NOVA_CHECK_THROWS(empty.connection());
        NOVA_CHECK_NO_THROW(empty.release());

        auto h1 = pool.acquire();
        nova::PooledConnection moved(std::move(h1));
        NOVA_CHECK_TRUE(moved.valid());
        NOVA_CHECK_FALSE(h1.valid());
        NOVA_CHECK_EQ(pool.inUse(), 1u);

        nova::PooledConnection assigned;
        assigned = std::move(moved);
        NOVA_CHECK_TRUE(assigned.valid());
        NOVA_CHECK_FALSE(moved.valid());
        NOVA_CHECK_EQ(pool.inUse(), 1u);        // move me double release nahi hua

        assigned.release();
        NOVA_CHECK_EQ(pool.inUse(), 0u);
        assigned.release();                      // dobara release -> kuch nahi
        NOVA_CHECK_EQ(pool.inUse(), 0u);
        NOVA_CHECK_EQ(pool.idle(), 1u);
        std::remove(path.c_str());
    }

    // ---- 6. band connection ko acquire par reconnect ----
    {
        const std::string path = nova::TempFile::uniquePath("nova_pool") + ".db";
        nova::ConnectionPool pool(path, 2);

        {
            auto handle = pool.acquire();
            handle->exec("CREATE TABLE t (id INTEGER PRIMARY KEY, v TEXT)");
            handle->query("INSERT INTO t (v) VALUES (?)", {"first"});
            handle.connection().close();        // jaan-bujh kar band
            NOVA_CHECK_FALSE(handle->isOpen());
        }
        NOVA_CHECK_EQ(pool.idle(), 1u);

        {
            auto handle = pool.acquire();        // reconnect hona chahiye
            NOVA_CHECK_TRUE(handle->isOpen());
            NOVA_CHECK_EQ(pool.reconnects(), 1u);
            NOVA_CHECK_EQ(pool.size(), 1u);      // naya connection nahi bana
            NOVA_CHECK_EQ(handle->query("SELECT COUNT(*) AS c FROM t").row(0).getInt("c"), 1);
        }
        std::remove(path.c_str());
    }

    // ---- 7. data file me rehta hai: do alag connections ek hi DB dekhte hain ----
    {
        const std::string path = nova::TempFile::uniquePath("nova_pool") + ".db";
        nova::ConnectionPool pool(path, 3);

        {
            auto writer = pool.acquire();
            writer->exec("CREATE TABLE notes (id INTEGER PRIMARY KEY, body TEXT)");
            writer->query("INSERT INTO notes (body) VALUES (?)", {"hello"});
        }
        auto reader = pool.acquire();
        NOVA_CHECK_TRUE(reader.valid());
        NOVA_CHECK_EQ(reader->query("SELECT COUNT(*) AS c FROM notes").row(0).getInt("c"), 1);
        NOVA_CHECK_STR_EQ(reader->query("SELECT body FROM notes").row(0).getString("body"), "hello");
        reader.release();

        // dusra connection bhi wahi file dekhta hai
        auto another = pool.acquire();
        NOVA_CHECK_EQ(pool.size(), 1u);          // wahi idle connection mila
        NOVA_CHECK_EQ(another->query("SELECT COUNT(*) AS c FROM notes").row(0).getInt("c"), 1);
        another.release();
        std::remove(path.c_str());
    }

    // ---- 8. closeAll: sab band, dobara use ho sakta hai ----
    {
        const std::string path = nova::TempFile::uniquePath("nova_pool") + ".db";
        nova::ConnectionPool pool(path, 3);

        auto a = pool.acquire();
        auto b = pool.acquire();
        a->exec("CREATE TABLE t (id INTEGER PRIMARY KEY)");
        NOVA_CHECK_EQ(pool.size(), 2u);
        NOVA_CHECK_EQ(pool.inUse(), 2u);

        pool.closeAll();
        NOVA_CHECK_EQ(pool.size(), 0u);
        NOVA_CHECK_EQ(pool.inUse(), 2u);         // handles abhi bahar hain
        NOVA_CHECK_FALSE(a->isOpen());
        NOVA_CHECK_FALSE(b->isOpen());

        a.release();
        b.release();
        NOVA_CHECK_EQ(pool.inUse(), 0u);
        NOVA_CHECK_EQ(pool.idle(), 0u);
        NOVA_CHECK_EQ(pool.size(), 0u);

        // pool phir se kaam karta hai
        {
            auto c = pool.acquire();
            NOVA_CHECK_TRUE(c->isOpen());
            NOVA_CHECK_EQ(pool.size(), 1u);
            NOVA_CHECK_EQ(c->query("SELECT COUNT(*) AS c FROM t").row(0).getInt("c"), 0);
        }
        NOVA_CHECK_EQ(pool.idle(), 1u);

        // closeAll bina koi handle bahar
        pool.closeAll();
        NOVA_CHECK_EQ(pool.size(), 0u);
        NOVA_CHECK_EQ(pool.idle(), 0u);
        std::remove(path.c_str());
    }

    // ---- 9. pool destroy hone par sab band (destructor closeAll karta hai) ----
    {
        const std::string path = nova::TempFile::uniquePath("nova_pool") + ".db";
        {
            nova::ConnectionPool pool(path, 2);
            auto handle = pool.acquire();
            handle->exec("CREATE TABLE t (id INTEGER PRIMARY KEY)");
            handle->query("INSERT INTO t (id) VALUES (?)", {7});
            NOVA_CHECK_TRUE(handle->isOpen());
            handle.release();
            NOVA_CHECK_EQ(pool.idle(), 1u);
        }
        // naya pool usi file par -> data wahi hai
        nova::ConnectionPool fresh(path, 2);
        auto handle = fresh.acquire();
        NOVA_CHECK_EQ(handle->query("SELECT COUNT(*) AS c FROM t").row(0).getInt("c"), 1);
        NOVA_CHECK_EQ(handle->query("SELECT id FROM t").row(0).getInt("id"), 7);
        std::remove(path.c_str());
    }

    // ---- 10. pool ke saath QueryBuilder ----
    {
        const std::string path = nova::TempFile::uniquePath("nova_pool") + ".db";
        nova::ConnectionPool pool(path, 2);

        auto conn = pool.acquire();
        conn->exec("CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT, age INTEGER)");
        conn->table("users").insert(nova::QueryRow{{"name", "Ram"}, {"age", 30}});
        conn->table("users").insert(nova::QueryRow{{"name", "Sita"}, {"age", 17}});
        NOVA_CHECK_EQ(conn->table("users").where("age", ">=", 18).count(), 1);
        NOVA_CHECK_EQ(conn->table("users").where("age", "<", 18).remove(), 1);
        NOVA_CHECK_EQ(conn->table("users").count(), 1);
        conn.release();

        auto conn2 = pool.acquire();
        NOVA_CHECK_STR_EQ(conn2->table("users").first().row(0).getString("name"), "Ram");
        conn2.release();
        std::remove(path.c_str());
    }

    NOVA_TEST_END()
}
