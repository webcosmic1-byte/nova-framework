// ============================================================
//  PostgreSQL driver tests — jo cheezein server ke bina test ho sakti hain
//
//  DSN parsing, `?` -> `$n` translation, protocol helpers (startup message,
//  md5 / SCRAM-SHA-256, RowDescription/DataRow parse), DriverFactory aur
//  band port par connect fail hona.
//
//  Live server test: env NOVA_TEST_PG_DSN set ho to ek chhota smoke test,
//  warna SKIP (pass).
// ============================================================

#include <nova/Database.hpp>
#include <nova/Test.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

NOVA_TEST_MAIN("nova::PostgresDriver (protocol + DSN, no server)")
{
    // ---- 1. DSN parsing ----
    {
        nova::Dsn dsn = nova::parseDsn("postgres://nova:secret@db.local:5433/app?sslmode=disable",
                                       "postgres", 5432);
        NOVA_CHECK_STR_EQ(dsn.scheme, "postgres");
        NOVA_CHECK_STR_EQ(dsn.user, "nova");
        NOVA_CHECK_STR_EQ(dsn.password, "secret");
        NOVA_CHECK_STR_EQ(dsn.host, "db.local");
        NOVA_CHECK_EQ(dsn.port, 5433);
        NOVA_CHECK_STR_EQ(dsn.database, "app");
        NOVA_CHECK_EQ(dsn.params.size(), static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(dsn.params.at("sslmode"), "disable");
    }

    // default port + bina password + percent-encoded password
    {
        nova::Dsn plain = nova::parseDsn("postgres://ram@localhost/test", "postgres", 5432);
        NOVA_CHECK_EQ(plain.port, 5432);
        NOVA_CHECK_STR_EQ(plain.user, "ram");
        NOVA_CHECK_STR_EQ(plain.password, "");
        NOVA_CHECK_STR_EQ(plain.database, "test");

        nova::Dsn encoded = nova::parseDsn("postgres://ram:p%40ss%3A1@127.0.0.1/db",
                                           "postgres", 5432);
        NOVA_CHECK_STR_EQ(encoded.password, "p@ss:1");
        NOVA_CHECK_STR_EQ(encoded.host, "127.0.0.1");
    }

    // galat DSN -> DbError
    {
        NOVA_CHECK_THROWS(nova::parseDsn("localhost:5432", "postgres", 5432));
        NOVA_CHECK_THROWS(nova::parseDsn("mysql://u:p@h/db", "postgres", 5432));
        NOVA_CHECK_THROWS(nova::parseDsn("postgres:///db", "postgres", 5432));
        NOVA_CHECK_THROWS(nova::parseDsn("postgres://u:p@host:abc/db", "postgres", 5432));
        NOVA_CHECK_THROWS(nova::parseDsn("postgres://u:p@host:99999/db", "postgres", 5432));
    }

    // ---- 2. `?` -> `$n` translation ----
    {
        NOVA_CHECK_STR_EQ(nova::pg::translatePlaceholders("SELECT * FROM t WHERE a = ? AND b = ?"),
                          "SELECT * FROM t WHERE a = $1 AND b = $2");
        // string literal, quoted identifier, comments ke andar kuch nahi badalta
        NOVA_CHECK_STR_EQ(
            nova::pg::translatePlaceholders("SELECT '?' , \"?\", ? -- ?\n /* ? */ WHERE x = ?"),
            "SELECT '?' , \"?\", $1 -- ?\n /* ? */ WHERE x = $2");
        // escaped quote ('' ) literal ke andar
        NOVA_CHECK_STR_EQ(nova::pg::translatePlaceholders("SELECT 'it''s ?' , ?"),
                          "SELECT 'it''s ?' , $1");
        NOVA_CHECK_STR_EQ(nova::pg::translatePlaceholders("UPDATE t SET a = ?"), "UPDATE t SET a = $1");
    }

    // ---- 3. startup message bytes ----
    {
        const std::string msg = nova::pg::startupMessage("ram", "app");
        // length = 4 + 4 + ("user\0" 5 + "ram\0" 4) + ("database\0" 9 + "app\0" 4) + 1
        NOVA_CHECK_EQ(msg.size(), static_cast<std::size_t>(4 + 4 + 5 + 4 + 9 + 4 + 1));
        NOVA_CHECK_EQ(nova::pg::readInt32(msg, 0), static_cast<std::int32_t>(msg.size()));
        NOVA_CHECK_EQ(nova::pg::readInt32(msg, 4), 196608);          // protocol 3.0
        NOVA_CHECK_STR_EQ(msg.substr(8, 5), std::string("user\0", 5));
        NOVA_CHECK_TRUE(msg.back() == '\0');
    }

    // ---- 4. message framing ----
    {
        const std::string payload("SELECT 1\0", 9);
        const std::string framed = nova::pg::message('Q', payload);
        NOVA_CHECK_EQ(framed[0], 'Q');
        NOVA_CHECK_EQ(nova::pg::readInt32(framed, 1), 13);          // 4 + 9 payload bytes
        NOVA_CHECK_STR_EQ(framed.substr(5), payload);
    }

    // ---- 5. MD5 auth ----
    {
        NOVA_CHECK_STR_EQ(nova::pg::md5Password("password", "postgres", "1234"),
                          "md596cf25f63db83830eae3750156eedebf");
    }

    // ---- 6. SCRAM-SHA-256 (RFC 7677 test vector) ----
    {
        const std::string clientFirstBare = "n=user,r=rOprNGfwEbeRWgbNEkqO";
        const std::string serverFirst =
            "r=rOprNGfwEbeRWgbNEkqO%hvYDpWUa2RaTCAfuxFIlj)hNlF$k0,s=W22ZaJ0SNY7soEsUEjb6gQ==,i=4096";
        const nova::pg::ScramServerFirst parsed = nova::pg::parseScramServerFirst(serverFirst);
        NOVA_CHECK_EQ(parsed.iterations, 4096);
        NOVA_CHECK_EQ(parsed.salt.size(), static_cast<std::size_t>(16));
        NOVA_CHECK_STR_EQ(parsed.nonce, "rOprNGfwEbeRWgbNEkqO%hvYDpWUa2RaTCAfuxFIlj)hNlF$k0");

        const nova::pg::ScramProof proof =
            nova::pg::scramProof("pencil", clientFirstBare, serverFirst);
        NOVA_CHECK_STR_EQ(proof.clientFinal,
                          "c=biws,r=rOprNGfwEbeRWgbNEkqO%hvYDpWUa2RaTCAfuxFIlj)hNlF$k0,"
                          "p=dHzbZapWIk4jUhN+Ute9ytag9zjfMHgsqmmiz7AndVQ=");
        NOVA_CHECK_STR_EQ(proof.serverSignature, "6rriTRBi23WpRR/wtup+mMhUZUn/dB5nLTJRsjl95G4=");

        NOVA_CHECK_STR_EQ(nova::pg::scramClientFirstBare("user", "abc"), "n=user,r=abc");
    }

    // ---- 7. RowDescription + DataRow parsing ----
    {
        // do column: id (int4, oid 23), name (text, oid 25)
        std::string description;
        nova::pg::putInt16(description, 2);
        description += "id";
        description.push_back('\0');
        nova::pg::putInt32(description, 0);      // table oid
        nova::pg::putInt16(description, 0);      // attr
        nova::pg::putInt32(description, 23);     // type oid
        nova::pg::putInt16(description, 4);      // typlen
        nova::pg::putInt32(description, -1);     // typmod
        nova::pg::putInt16(description, 0);      // format
        description += "name";
        description.push_back('\0');
        nova::pg::putInt32(description, 0);
        nova::pg::putInt16(description, 0);
        nova::pg::putInt32(description, 25);
        nova::pg::putInt16(description, -1);
        nova::pg::putInt32(description, -1);
        nova::pg::putInt16(description, 0);

        const std::vector<nova::pg::ColumnDesc> columns = nova::pg::parseRowDescription(description);
        NOVA_CHECK_EQ(columns.size(), static_cast<std::size_t>(2));
        NOVA_CHECK_STR_EQ(columns[0].name, "id");
        NOVA_CHECK_EQ(columns[0].typeOid, 23);
        NOVA_CHECK_STR_EQ(columns[1].name, "name");
        NOVA_CHECK_EQ(columns[1].typeOid, 25);

        std::string dataRow;
        nova::pg::putInt16(dataRow, 2);
        nova::pg::putInt32(dataRow, 2);
        dataRow += "42";
        nova::pg::putInt32(dataRow, 3);
        dataRow += "Ram";

        const std::vector<nova::Value> row = nova::pg::parseDataRow(dataRow, columns);
        NOVA_CHECK_EQ(row.size(), static_cast<std::size_t>(2));
        NOVA_CHECK_TRUE(row[0].isInt());
        NOVA_CHECK_EQ(row[0].toInt(), 42);
        NOVA_CHECK_TRUE(row[1].isText());
        NOVA_CHECK_STR_EQ(row[1].toText(), "Ram");

        // NULL cell (-1 length)
        std::string nullRow;
        nova::pg::putInt16(nullRow, 2);
        nova::pg::putInt32(nullRow, 1);
        nullRow += "7";
        nova::pg::putInt32(nullRow, -1);
        const std::vector<nova::Value> nullValues = nova::pg::parseDataRow(nullRow, columns);
        NOVA_CHECK_EQ(nullValues.size(), static_cast<std::size_t>(2));
        NOVA_CHECK_TRUE(nullValues[1].isNull());
    }

    // ---- 8. CommandComplete tag + ErrorResponse ----
    {
        NOVA_CHECK_EQ(nova::pg::commandTagChanges("INSERT 0 3"), 3);
        NOVA_CHECK_EQ(nova::pg::commandTagChanges("UPDATE 5"), 5);
        NOVA_CHECK_EQ(nova::pg::commandTagChanges("DELETE 0"), 0);
        NOVA_CHECK_EQ(nova::pg::commandTagChanges("SELECT 12"), 12);
        NOVA_CHECK_EQ(nova::pg::commandTagChanges("CREATE TABLE"), -1);

        std::string error;
        error.push_back('S');
        error += "ERROR";
        error.push_back('\0');
        error.push_back('C');
        error += "42P01";
        error.push_back('\0');
        error.push_back('M');
        error += "relation \"users\" does not exist";
        error.push_back('\0');
        error.push_back('\0');
        NOVA_CHECK_STR_EQ(nova::pg::errorMessage(error),
                          "relation \"users\" does not exist (SQLSTATE 42P01)");
    }

    // ---- 9. DriverFactory me postgres ----
    {
        const std::vector<std::string> names = nova::DriverFactory::available();
        NOVA_CHECK_TRUE(std::find(names.begin(), names.end(), "postgres") != names.end());
        NOVA_CHECK_TRUE(std::find(names.begin(), names.end(), "sqlite") != names.end());
        NOVA_CHECK_TRUE(nova::DriverFactory::supports("postgres"));

        std::unique_ptr<nova::Driver> driver = nova::DriverFactory::create("postgres");
        NOVA_CHECK_TRUE(driver != nullptr);
        NOVA_CHECK_STR_EQ(std::string(driver->name()), "postgres");
        NOVA_CHECK_FALSE(driver->isOpen());

        // khali DSN -> DbError, crash nahi
        NOVA_CHECK_THROWS(driver->open("not-a-dsn"));
    }

    // ---- 10. band port par connect -> DbError (hang/crash nahi) ----
    {
        nova::PostgresDriver driver;
        NOVA_CHECK_THROWS(driver.open("postgres://ram:secret@127.0.0.1:1/app"));
        NOVA_CHECK_FALSE(driver.isOpen());
        NOVA_CHECK_THROWS(driver.exec("SELECT 1"));

        nova::Connection db;
        NOVA_CHECK_THROWS(db.openDriver("postgres", "postgres://ram:secret@127.0.0.1:1/app"));
        NOVA_CHECK_FALSE(db.isOpen());
    }

    // ---- 11. sslmode parsing (har value + invalid) ----
    {
        const std::map<std::string, std::string> none;
        const nova::SslConfig def = nova::parsePgSslMode(none);
        NOVA_CHECK_STR_EQ(def.mode, "prefer");          // default
        NOVA_CHECK_TRUE(def.wantTls);
        NOVA_CHECK_FALSE(def.requireTls);
        NOVA_CHECK_FALSE(def.verifyPeer);
        NOVA_CHECK_FALSE(def.verifyHost);

        auto mode = [](const std::string& value) {
            std::map<std::string, std::string> params;
            params["sslmode"] = value;
            return nova::parsePgSslMode(params);
        };

        const nova::SslConfig off = mode("disable");
        NOVA_CHECK_FALSE(off.wantTls);
        NOVA_CHECK_FALSE(off.requireTls);

        const nova::SslConfig allow = mode("allow");
        NOVA_CHECK_TRUE(allow.wantTls);
        NOVA_CHECK_FALSE(allow.requireTls);           // 'N' aaye to plaintext chalega

        const nova::SslConfig prefer = mode("prefer");
        NOVA_CHECK_TRUE(prefer.wantTls);
        NOVA_CHECK_FALSE(prefer.requireTls);

        const nova::SslConfig require = mode("require");
        NOVA_CHECK_TRUE(require.wantTls);
        NOVA_CHECK_TRUE(require.requireTls);
        NOVA_CHECK_FALSE(require.verifyPeer);         // encrypt, cert check nahi (Neon)
        NOVA_CHECK_FALSE(require.verifyHost);

        const nova::SslConfig verifyCa = mode("verify-ca");
        NOVA_CHECK_TRUE(verifyCa.requireTls);
        NOVA_CHECK_TRUE(verifyCa.verifyPeer);
        NOVA_CHECK_FALSE(verifyCa.verifyHost);

        const nova::SslConfig verifyFull = mode("verify-full");
        NOVA_CHECK_TRUE(verifyFull.requireTls);
        NOVA_CHECK_TRUE(verifyFull.verifyPeer);
        NOVA_CHECK_TRUE(verifyFull.verifyHost);

        // case-insensitive
        NOVA_CHECK_TRUE(mode("REQUIRE").requireTls);

        // invalid -> DbError (value + allowed list ke saath)
        NOVA_CHECK_THROWS(mode("bogus"));
        NOVA_CHECK_THROWS(mode("verify_ca"));
        std::string message;
        try {
            mode("nonsense");
        } catch (const nova::DbError& error) {
            message = error.what();
        }
        NOVA_CHECK_TRUE(message.find("nonsense") != std::string::npos);
        NOVA_CHECK_TRUE(message.find("verify-full") != std::string::npos);
    }

    // ---- 12. SSLRequest bytes (8 bytes, code 80877103) ----
    {
        const std::string request = nova::pg::sslRequest();
        NOVA_CHECK_EQ(request.size(), static_cast<std::size_t>(8));
        NOVA_CHECK_EQ(nova::pg::readInt32(request, 0), 8);
        NOVA_CHECK_EQ(nova::pg::readInt32(request, 4), 80877103);
        NOVA_CHECK_EQ(static_cast<unsigned char>(request[4]), static_cast<unsigned char>(0x04));
        NOVA_CHECK_EQ(static_cast<unsigned char>(request[7]), static_cast<unsigned char>(0x2f));  // 0x04d2162f
    }

    // ---- 13. timeouts (defaults + override + invalid) ----
    {
        const nova::Timeouts defaults = nova::parseTimeouts({});
        NOVA_CHECK_EQ(defaults.connectMs, 10000);      // 10s default
        NOVA_CHECK_EQ(defaults.readMs, 0);             // no timeout
        NOVA_CHECK_EQ(defaults.writeMs, 0);

        std::map<std::string, std::string> params;
        params["connect_timeout"] = "3";
        params["read_timeout"] = "7";
        params["write_timeout"] = "0";
        const nova::Timeouts tuned = nova::parseTimeouts(params);
        NOVA_CHECK_EQ(tuned.connectMs, 3000);
        NOVA_CHECK_EQ(tuned.readMs, 7000);
        NOVA_CHECK_EQ(tuned.writeMs, 0);

        std::map<std::string, std::string> bad;
        bad["connect_timeout"] = "abc";
        NOVA_CHECK_THROWS(nova::parseTimeouts(bad));
    }

    // ---- 14. sslmode=require: TLS off build me saaf DbError ----
    {
        bool threw = false;
        std::string message;
        try {
            nova::PostgresDriver driver;
            driver.open("postgres://ram:secret@127.0.0.1:1/app?sslmode=require");
        } catch (const nova::DbError& error) {
            threw = true;
            message = error.what();
        }
        NOVA_CHECK_TRUE(threw);
        if (!nova::tlsAvailable()) {
            // OpenSSL ke bina: connect se pehle hi saaf message
            NOVA_CHECK_TRUE(message.find("TLS support off") != std::string::npos);
        }
        // TLS on build me connect fail (band port) — par message TLS ka nahi
        // Plaintext path hamesha chalna chahiye (sslmode=disable / prefer)
        nova::PostgresDriver plain;
        NOVA_CHECK_THROWS(plain.open("postgres://ram:secret@127.0.0.1:1/app?sslmode=disable"));
        NOVA_CHECK_THROWS(plain.open("postgres://ram:secret@127.0.0.1:1/app"));
    }

    // ---- 15. live smoke test (sirf NOVA_TEST_PG_DSN set ho to) ----
    {
        const char* dsn = std::getenv("NOVA_TEST_PG_DSN");
        if (dsn == nullptr || *dsn == '\0') {
            std::printf("SKIP: NOVA_TEST_PG_DSN not set (no live PostgreSQL server)\n");
        } else {
            nova::Connection db;
            db.openDriver("postgres", dsn);
            auto one = db.query("SELECT 1 AS one, 'ram' AS name");
            NOVA_CHECK_EQ(one.rowCount(), static_cast<std::size_t>(1));
            NOVA_CHECK_EQ(one.row(0).getInt("one"), 1);
            NOVA_CHECK_STR_EQ(one.row(0).getString("name"), "ram");
            db.close();
        }
    }
}
NOVA_TEST_END()
