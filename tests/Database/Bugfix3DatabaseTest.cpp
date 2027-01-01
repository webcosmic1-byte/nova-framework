// ============================================================
//  tests/Database/Bugfix3DatabaseTest.cpp
//  Database/Queue bugfix regression tests (findings 23, 24, 25, 29, 30)
//
//  Sab kuch in-process hai: SQLite ":memory:", temp folder
//  (nova::TempFile::uniquePath) aur DSN/dialect parsing — koi live
//  server nahi, koi network nahi.
// ============================================================

#include <nova/Database.hpp>
#include <nova/File/FileError.hpp>
#include <nova/File/FileSystem.hpp>
#include <nova/File/TempFile.hpp>
#include <nova/Queue.hpp>
#include <nova/Test.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

// har test me ek hi fixed "abhi" — job ka availableAt default 0 hai, isliye due hai
const std::int64_t kNow = 4102444800LL;

bool has(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

// ek column jis par text default lagaya gaya hai
std::string defaultSql(const std::string& driver, const std::string& defaultText)
{
    const nova::Dialect d = nova::Dialect::forDriver(driver);
    const std::vector<std::string> statements =
        nova::Schema::createStatements(d, "t", [&defaultText](nova::Table& t) {
            t.text("p").defaultTo(defaultText);
        });
    return statements.empty() ? std::string() : statements.front();
}

nova::Job makeJob(const std::string& id, const std::string& name = "work")
{
    nova::Job job;
    job.id = id;
    job.name = name;
    job.payload = nova::Json(id);
    return job;
}

} // namespace

NOVA_TEST_MAIN("nova::Database/Queue bugfix3")

// Windows par crash hone par stdout buffered me kho jaata hai -> last
// check dikh jaye isliye unbuffered.
std::setvbuf(stdout, nullptr, _IONBF, 0);

{
    // ---- #23 Schema::literal(): MySQL me backslash escape hota hai ----
    {
        // SQLite/PostgreSQL output bilkul pehle jaisa (backslash normal char)
        NOVA_CHECK_STR_EQ(nova::Schema::literal(nova::Value("C:\\temp")), "'C:\\temp'");
        NOVA_CHECK_STR_EQ(nova::Schema::literal(nova::Value("O'Brien")), "'O''Brien'");
        NOVA_CHECK_STR_EQ(nova::Schema::literal(nova::Value(42)), "42");

        // SQLite aur Postgres ka DDL byte-identical rehta hai
        const std::string sqliteSql = defaultSql("sqlite", "C:\\temp");
        NOVA_CHECK_TRUE(has(sqliteSql, "DEFAULT 'C:\\temp'"));
        NOVA_CHECK_FALSE(has(sqliteSql, "C:\\\\temp"));
        const std::string pgSql = defaultSql("postgres", "C:\\temp");
        NOVA_CHECK_TRUE(has(pgSql, "DEFAULT 'C:\\temp'"));

        // MySQL: backslash double hota hai, warna '\t' tab ban jaata hai
        const std::string mysqlSql = defaultSql("mysql", "C:\\temp");
        NOVA_CHECK_TRUE(has(mysqlSql, "DEFAULT 'C:\\\\temp'"));

        // Aakhir me backslash: pehle DEFAULT 'foo\' closing quote kha jaata tha
        const std::string mysqlTail = defaultSql("mysql", "foo\\");
        NOVA_CHECK_TRUE(has(mysqlTail, "DEFAULT 'foo\\\\'"));

        // NUL / newline / carriage return bhi escape
        const std::string mysqlCtrl = defaultSql("mysql", std::string("a\nb\rc"));
        NOVA_CHECK_TRUE(has(mysqlCtrl, "DEFAULT 'a\\nb\\rc'"));
        const std::string mysqlNul = defaultSql("mysql", std::string("a\0b", 3));
        NOVA_CHECK_TRUE(has(mysqlNul, "DEFAULT 'a\\0b'"));

        // quote + backslash ek saath
        const std::string mysqlBoth = defaultSql("mysql", "a\\'b");
        NOVA_CHECK_TRUE(has(mysqlBoth, "DEFAULT 'a\\\\''b'"));

        // non-text default par koi change nahi
        const nova::Dialect my = nova::Dialect::forDriver("mysql");
        const std::vector<std::string> intDefault =
            nova::Schema::createStatements(my, "t", [](nova::Table& t) {
                t.integer("n").defaultTo(7);
            });
        NOVA_CHECK_TRUE(!intDefault.empty());
        NOVA_CHECK_TRUE(has(intDefault.front(), "DEFAULT 7"));
    }

    // ---- #24 migration = ek transaction: SQLite/PG haan, MySQL nahi ----
    {
        NOVA_CHECK_TRUE(nova::Migrator::ddlIsTransactional(nova::Dialect::forDriver("sqlite")));
        NOVA_CHECK_TRUE(nova::Migrator::ddlIsTransactional(nova::Dialect::forDriver("postgres")));
        NOVA_CHECK_FALSE(nova::Migrator::ddlIsTransactional(nova::Dialect::forDriver("mysql")));
        NOVA_CHECK_FALSE(nova::Migrator::ddlIsTransactional(nova::Dialect::forDriver("mariadb")));

        // SQLite par guarantee wahi hai: up() throw kare to DDL bhi wapas
        nova::Connection db;
        db.open(":memory:");
        nova::Migrator m(db);
        m.add("001_fail",
              [](nova::Connection& c) {
                  c.exec("CREATE TABLE half_done (id INTEGER PRIMARY KEY)");
                  throw std::runtime_error("up() ke beech me boom");
              },
              [](nova::Connection&) {});

        bool threw = false;
        std::string message;
        try {
            m.migrate();
        } catch (const std::exception& e) {
            threw = true;
            message = e.what();
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_STR_EQ(message, "up() ke beech me boom");   // original exception hi aage
        NOVA_CHECK_FALSE(nova::Schema::hasTable(db, "half_done"));   // DDL rollback ho gaya
        NOVA_CHECK_FALSE(m.isApplied("001_fail"));                   // version table me row nahi
        NOVA_CHECK_EQ(m.appliedCount(), static_cast<std::size_t>(0));

        // ab wahi migration theek se chalti hai (dobara migrate())
        nova::Migrator m2(db);
        m2.add("001_fail",
               [](nova::Connection& c) {
                   nova::Schema::create(c, "half_done", [](nova::Table& t) {
                       t.increments();
                   });
               },
               [](nova::Connection& c) { nova::Schema::dropIfExists(c, "half_done"); });
        NOVA_CHECK_EQ(m2.migrate(), 1);
        NOVA_CHECK_TRUE(nova::Schema::hasTable(db, "half_done"));
        NOVA_CHECK_TRUE(m2.isApplied("001_fail"));

        // down() fail hone par bhi wahi: rollback + original exception
        nova::Migrator m3(db);
        m3.add("001_fail",
               [](nova::Connection&) {},
               [](nova::Connection&) { throw std::runtime_error("down() me boom"); });
        bool downThrew = false;
        std::string downMessage;
        try {
            m3.rollback();
        } catch (const std::exception& e) {
            downThrew = true;
            downMessage = e.what();
        }
        NOVA_CHECK_TRUE(downThrew);
        NOVA_CHECK_STR_EQ(downMessage, "down() me boom");
        NOVA_CHECK_TRUE(m3.isApplied("001_fail"));   // migration applied hi rehti hai
    }

    // ---- #29 DSN error message me plaintext password nahi ----
    {
        // "://" hi nahi -> "invalid DSN '...'" wala message
        bool threw = false;
        std::string message;
        try {
            nova::parseDsn("postgres:user:s3cretPw@dbhost/db", "postgres", 5432);
        } catch (const nova::DbError& e) {
            threw = true;
            message = e.what();
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_FALSE(has(message, "s3cretPw"));
        NOVA_CHECK_TRUE(has(message, "***"));

        // password me '@' ho (percent-encoding ke bina) -> wo bhi chhupe
        threw = false;
        message.clear();
        try {
            nova::parseDsn("nonsense://user:p@ss@host/db", "postgres", 5432);
        } catch (const nova::DbError& e) {
            threw = true;
            message = e.what();
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_FALSE(has(message, "p@ss"));

        // scheme galat: message me dsn hi nahi jaata, phir bhi password nahi
        threw = false;
        message.clear();
        try {
            nova::parseDsn("mysql://user:s3cretPw@dbhost:3306/db", "postgres", 5432);
        } catch (const nova::DbError& e) {
            threw = true;
            message = e.what();
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_FALSE(has(message, "s3cretPw"));

        // port galat: message me sirf port ka text
        threw = false;
        message.clear();
        try {
            nova::parseDsn("postgres://user:s3cretPw@dbhost:abc/db", "postgres", 5432);
        } catch (const nova::DbError& e) {
            threw = true;
            message = e.what();
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_FALSE(has(message, "s3cretPw"));

        // host khaali
        threw = false;
        message.clear();
        try {
            nova::parseDsn("postgres://user:s3cretPw@/db", "postgres", 5432);
        } catch (const nova::DbError& e) {
            threw = true;
            message = e.what();
        }
        NOVA_CHECK_TRUE(threw);
        NOVA_CHECK_FALSE(has(message, "s3cretPw"));

        // theek DSN parse hone par password waise hi milta hai
        const nova::Dsn ok = nova::parseDsn("postgres://user:s3cretPw@dbhost:5433/mydb", "postgres", 5432);
        NOVA_CHECK_STR_EQ(ok.user, "user");
        NOVA_CHECK_STR_EQ(ok.password, "s3cretPw");
        NOVA_CHECK_STR_EQ(ok.host, "dbhost");
        NOVA_CHECK_EQ(ok.port, 5433);
    }

    // ---- #25 FileQueue: doosra process/worker job overwrite na kare ----
    {
        const std::string dir = nova::TempFile::uniquePath("nova-fq-bugfix3");
        nova::FileQueue queue(dir);

        // next sequence ka naam pehle se ek directory ki tarah "le liya gaya":
        // exclusive create fail (EEXIST) hone par agla sequence milna chahiye,
        // job gum nahi honi chahiye.
        nova::FileSystem::createDirectories(dir + "/jobs/0000000001_job-a.json");
        nova::FileSystem::writeAll(dir + "/jobs/0000000001_job-a.json/.keep", "x");

        queue.push(makeJob("job-a"));
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(1));

        nova::Job out;
        NOVA_CHECK_TRUE(queue.pop(out, kNow));
        NOVA_CHECK_STR_EQ(out.id, "job-a");
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(0));

        // doosra worker pehle se claim ki hui file ko nahi uthta
        queue.push(makeJob("job-b"));
        const std::vector<std::string> files = nova::FileSystem::listFiles(dir + "/jobs");
        std::string jobFile;
        for (const std::string& p : files) {
            if (p.find("job-b") != std::string::npos) jobFile = p;
        }
        NOVA_CHECK_TRUE(!jobFile.empty());
        const std::string claimed = jobFile + ".claimed-999999-0";
        nova::FileSystem::rename(jobFile, claimed);
        NOVA_CHECK_FALSE(queue.pop(out, kNow));                       // koi aur utha chuka hai
        NOVA_CHECK_TRUE(nova::FileSystem::exists(claimed));     // uski claim ko chheda nahi
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(0));
        nova::FileSystem::remove(claimed);

        // do thread (= do worker) ek saath pop karein: har job sirf ek baar
        const int total = 40;
        for (int i = 0; i < total; ++i) {
            queue.push(makeJob("conc-" + std::to_string(i)));
        }
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(total));

        nova::FileQueue workerA(dir);
        nova::FileQueue workerB(dir);
        std::vector<std::string> gotA;
        std::vector<std::string> gotB;
        std::thread ta([&workerA, &gotA]() {
            nova::Job job;
            while (workerA.pop(job, kNow)) gotA.push_back(job.id);
        });
        std::thread tb([&workerB, &gotB]() {
            nova::Job job;
            while (workerB.pop(job, kNow)) gotB.push_back(job.id);
        });
        ta.join();
        tb.join();

        NOVA_CHECK_EQ(gotA.size() + gotB.size(), static_cast<std::size_t>(total));
        std::vector<std::string> all = gotA;
        all.insert(all.end(), gotB.begin(), gotB.end());
        std::sort(all.begin(), all.end());
        all.erase(std::unique(all.begin(), all.end()), all.end());
        NOVA_CHECK_EQ(all.size(), static_cast<std::size_t>(total));   // koi job do baar nahi
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(0));

        // do thread ek saath push karein: koi job overwrite nahi hoti
        nova::FileQueue pushA(dir);
        nova::FileQueue pushB(dir);
        const int each = 25;
        std::thread pa([&pushA, each]() {
            for (int i = 0; i < each; ++i) pushA.push(makeJob("pa-" + std::to_string(i)));
        });
        std::thread pb([&pushB, each]() {
            for (int i = 0; i < each; ++i) pushB.push(makeJob("pb-" + std::to_string(i)));
        });
        pa.join();
        pb.join();
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(each * 2));

        std::vector<std::string> pushed;
        nova::Job job;
        while (queue.pop(job, kNow)) pushed.push_back(job.id);
        std::sort(pushed.begin(), pushed.end());
        pushed.erase(std::unique(pushed.begin(), pushed.end()), pushed.end());
        NOVA_CHECK_EQ(pushed.size(), static_cast<std::size_t>(each * 2));

        nova::FileSystem::removeAll(dir);
    }

    // ---- #30 publish fail ho to chup-chaap job gum nahi hoti ----
    {
        const std::string dir = nova::TempFile::uniquePath("nova-fq-bugfix3-io");
        nova::FileQueue queue(dir);
        queue.push(makeJob("keep-me"));
        NOVA_CHECK_EQ(queue.size(), static_cast<std::size_t>(1));

        // jobs folder ki jagah ek file rakh do: push ko error dena chahiye,
        // chup-chaap "success" nahi bolna chahiye.
        nova::FileSystem::removeAll(dir + "/jobs");
        nova::FileSystem::writeAll(dir + "/jobs", "not a directory");
        bool threw = false;
        try {
            queue.push(makeJob("lost-job"));
        } catch (const std::exception&) {
            threw = true;
        }
        NOVA_CHECK_TRUE(threw);

        nova::FileSystem::removeAll(dir);
        NOVA_CHECK_FALSE(nova::FileSystem::exists(dir));
    }
}
NOVA_TEST_END()
