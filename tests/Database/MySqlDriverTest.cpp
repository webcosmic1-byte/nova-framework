// ============================================================
//  MySQL driver tests — jo cheezein server ke bina test ho sakti hain
//
//  DSN parsing, length-encoded ints, handshake v10 parse, OK/ERR/EOF packet
//  parse, mysql_native_password / caching_sha2_password scramble, literal
//  escaping + `?` binding, DriverFactory aur band port par connect fail.
//
//  Live server test: env NOVA_TEST_MYSQL_DSN set ho to smoke test, warna SKIP.
// ============================================================

#include <nova/Database.hpp>
#include <nova/Test.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace {

std::string hexOf(const std::string& bytes)
{
    static const char* digits = "0123456789abcdef";
    std::string out;
    for (unsigned char ch : bytes) {
        out.push_back(digits[(ch >> 4) & 0x0f]);
        out.push_back(digits[ch & 0x0f]);
    }
    return out;
}

void putU16(std::string& out, unsigned int value)
{
    out.push_back(static_cast<char>(value & 0xff));
    out.push_back(static_cast<char>((value >> 8) & 0xff));
}

void putU32(std::string& out, unsigned long value)
{
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<char>((value >> (8 * i)) & 0xff));
}

} // namespace

NOVA_TEST_MAIN("nova::MySqlDriver (protocol + DSN, no server)")
{
    // ---- 1. DSN parsing ----
    {
        nova::Dsn dsn = nova::parseDsn("mysql://nova:secret@db.local:3307/app", "mysql", 3306);
        NOVA_CHECK_STR_EQ(dsn.scheme, "mysql");
        NOVA_CHECK_STR_EQ(dsn.user, "nova");
        NOVA_CHECK_STR_EQ(dsn.password, "secret");
        NOVA_CHECK_STR_EQ(dsn.host, "db.local");
        NOVA_CHECK_EQ(dsn.port, 3307);
        NOVA_CHECK_STR_EQ(dsn.database, "app");

        nova::Dsn plain = nova::parseDsn("mysql://root@127.0.0.1/test", "mysql", 3306);
        NOVA_CHECK_EQ(plain.port, 3306);
        NOVA_CHECK_STR_EQ(plain.password, "");

        NOVA_CHECK_THROWS(nova::parseDsn("mysql://root@127.0.0.1:notaport/test", "mysql", 3306));
        NOVA_CHECK_THROWS(nova::parseDsn("postgres://root@127.0.0.1/test", "mysql", 3306));
    }

    // ---- 2. length-encoded integers ----
    {
        struct Case {
            std::uint64_t value;
            std::size_t bytes;
        };
        const Case cases[] = {{0, 1}, {250, 1}, {251, 3}, {65535, 3}, {65536, 4}, {16777215, 4},
                              {16777216, 9}, {4294967296ull, 9}};
        for (const Case& item : cases) {
            std::string encoded;
            nova::mysql::putLenEncInt(encoded, item.value);
            NOVA_CHECK_EQ(encoded.size(), item.bytes);
            std::size_t pos = 0;
            std::uint64_t decoded = 0;
            NOVA_CHECK_TRUE(nova::mysql::readLenEncInt(encoded, pos, decoded));
            NOVA_CHECK_EQ(decoded, item.value);
            NOVA_CHECK_EQ(pos, encoded.size());
        }
        // 0xfb = NULL -> false
        const std::string nullMarker(1, static_cast<char>(0xfb));
        std::size_t pos = 0;
        std::uint64_t decoded = 0;
        NOVA_CHECK_FALSE(nova::mysql::readLenEncInt(nullMarker, pos, decoded));
    }

    // ---- 3. handshake v10 parse ----
    {
        std::string payload;
        payload.push_back(10);                     // protocol version
        payload += "8.0.36";
        payload.push_back('\0');
        putU32(payload, 42);                       // connection id
        payload += "ABCDEFGH";                     // auth plugin data part 1 (8)
        payload.push_back('\0');                   // filler
        putU16(payload, 0xffff);                   // capability flags (lower)
        payload.push_back(45);                     // charset
        putU16(payload, 2);                        // status
        putU16(payload, 0x000f);                   // capability flags (upper)
        payload.push_back(21);                     // auth plugin data length
        payload.append(10, '\0');                  // reserved
        payload += "IJKLMNOPQRST";                 // part 2 (12 chars)
        payload.push_back('\0');                  // + NUL = 13 bytes (21 - 8)
        payload += "caching_sha2_password";
        payload.push_back('\0');

        const nova::mysql::Handshake handshake = nova::mysql::parseHandshake(payload);
        NOVA_CHECK_EQ(handshake.protocolVersion, 10);
        NOVA_CHECK_STR_EQ(handshake.serverVersion, "8.0.36");
        NOVA_CHECK_EQ(handshake.connectionId, static_cast<std::uint32_t>(42));
        NOVA_CHECK_EQ(handshake.charset, 45);
        NOVA_CHECK_STR_EQ(handshake.authPlugin, "caching_sha2_password");
        NOVA_CHECK_EQ(handshake.authPluginData.size(), static_cast<std::size_t>(20));
        NOVA_CHECK_STR_EQ(handshake.authPluginData, "ABCDEFGHIJKLMNOPQRST");
        NOVA_CHECK_EQ(handshake.capabilities & 0x0000ffffu, 0xffffu);
        NOVA_CHECK_EQ(handshake.capabilities & 0x000f0000u, 0x000f0000u);

        // bahut chhota packet -> DbError
        NOVA_CHECK_THROWS(nova::mysql::parseHandshake(std::string(1, '\x0a')));
    }

    // ---- 4. OK / ERR / EOF packets ----
    {
        std::string ok;
        ok.push_back('\0');
        ok.push_back(static_cast<char>(5));        // affected rows
        ok.push_back(static_cast<char>(9));        // last insert id
        putU16(ok, 2);                             // status
        putU16(ok, 0);                             // warnings
        NOVA_CHECK_TRUE(nova::mysql::isOkPacket(ok));
        const nova::mysql::OkPacket parsedOk = nova::mysql::parseOkPacket(ok);
        NOVA_CHECK_EQ(parsedOk.affectedRows, static_cast<std::uint64_t>(5));
        NOVA_CHECK_EQ(parsedOk.lastInsertId, static_cast<std::uint64_t>(9));
        NOVA_CHECK_EQ(parsedOk.warnings, 0);

        std::string err;
        err.push_back(static_cast<char>(0xff));
        putU16(err, 1146);
        err.push_back('#');
        err += "42S02";
        err += "Table 'app.users' doesn't exist";
        NOVA_CHECK_TRUE(nova::mysql::isErrPacket(err));
        const nova::mysql::ErrPacket parsedErr = nova::mysql::parseErrPacket(err);
        NOVA_CHECK_EQ(parsedErr.code, 1146);
        NOVA_CHECK_STR_EQ(parsedErr.sqlState, "42S02");
        NOVA_CHECK_STR_EQ(parsedErr.message, "Table 'app.users' doesn't exist");

        const std::string eof(1, static_cast<char>(0xfe));
        NOVA_CHECK_TRUE(nova::mysql::isEofPacket(eof));
        NOVA_CHECK_FALSE(nova::mysql::isEofPacket(err));
        NOVA_CHECK_FALSE(nova::mysql::isEofPacket(ok));
    }

    // ---- 5. auth scrambles ----
    {
        const std::string scramble = "12345678901234567890";   // 20 bytes
        NOVA_CHECK_STR_EQ(hexOf(nova::mysql::nativePasswordScramble("password", scramble)),
                          "1957dce2724282e018f40d905824cb6361f88d41");
        NOVA_CHECK_STR_EQ(hexOf(nova::mysql::cachingSha2Scramble("password", scramble)),
                          "718d80fb92b693f7ee1fcad95bfe7a2be1f332ac2c3ec6cdc85893b65b240650");
        // khali password -> khali response
        NOVA_CHECK_STR_EQ(nova::mysql::nativePasswordScramble("", scramble), "");
        NOVA_CHECK_STR_EQ(nova::mysql::cachingSha2Scramble("", scramble), "");
    }

    // ---- 6. literal escaping + `?` binding ----
    {
        NOVA_CHECK_STR_EQ(nova::mysql::escapeString("Ram"), "Ram");
        // quote ab `''` se escape hota hai (NO_BACKSLASH_ESCAPES me bhi safe)
        NOVA_CHECK_STR_EQ(nova::mysql::escapeString("O'Brien"), "O''Brien");
        NOVA_CHECK_STR_EQ(nova::mysql::escapeString("a\\b"), "a\\\\b");
        NOVA_CHECK_STR_EQ(nova::mysql::escapeString(std::string("a\0b", 3)), "a\\0b");
        NOVA_CHECK_STR_EQ(nova::mysql::escapeString("line\nnext"), "line\\nnext");
        NOVA_CHECK_STR_EQ(nova::mysql::escapeString("cr\r"), "cr\\r");
        NOVA_CHECK_STR_EQ(nova::mysql::escapeString(std::string(1, '\x1a')), "\\Z");
        NOVA_CHECK_STR_EQ(nova::mysql::quoteLiteral("Ram"), "'Ram'");

        NOVA_CHECK_STR_EQ(nova::mysql::valueToLiteral(nova::Value()), "NULL");
        NOVA_CHECK_STR_EQ(nova::mysql::valueToLiteral(nova::Value(42)), "42");
        NOVA_CHECK_STR_EQ(nova::mysql::valueToLiteral(nova::Value(-7LL)), "-7");
        NOVA_CHECK_STR_EQ(nova::mysql::valueToLiteral(nova::Value(3.5)), "3.5");
        NOVA_CHECK_STR_EQ(nova::mysql::valueToLiteral(nova::Value("Ram")), "'Ram'");

        const std::vector<nova::Value> params = {nova::Value("O'Brien"), nova::Value(30),
                                                 nova::Value()};
        NOVA_CHECK_STR_EQ(
            nova::mysql::bindParams("INSERT INTO users (name, age, note) VALUES (?, ?, ?)", params),
            "INSERT INTO users (name, age, note) VALUES ('O''Brien', 30, NULL)");
        NOVA_CHECK_EQ(nova::mysql::placeholderCount("SELECT * FROM t WHERE a = ? AND b = ?"),
                      static_cast<std::size_t>(2));
        // literal ke andar ka ? placeholder nahi hai
        NOVA_CHECK_EQ(nova::mysql::placeholderCount("SELECT '?', ? FROM t"),
                      static_cast<std::size_t>(1));
        NOVA_CHECK_STR_EQ(nova::mysql::bindParams("SELECT '?', ? FROM t", {nova::Value(1)}),
                          "SELECT '?', 1 FROM t");

        // param count galat -> DbError
        const std::vector<nova::Value> tooFew = {nova::Value(1)};
        NOVA_CHECK_THROWS(nova::mysql::bindParams("SELECT ?, ?", tooFew));
        const std::vector<nova::Value> tooMany = {nova::Value(1), nova::Value(2)};
        NOVA_CHECK_THROWS(nova::mysql::bindParams("SELECT ?", tooMany));
    }

    // ---- 7. DriverFactory me mysql ----
    {
        const std::vector<std::string> names = nova::DriverFactory::available();
        NOVA_CHECK_TRUE(std::find(names.begin(), names.end(), "mysql") != names.end());
        NOVA_CHECK_TRUE(nova::DriverFactory::supports("mysql"));

        std::unique_ptr<nova::Driver> driver = nova::DriverFactory::create("mysql");
        NOVA_CHECK_TRUE(driver != nullptr);
        NOVA_CHECK_STR_EQ(std::string(driver->name()), "mysql");
        NOVA_CHECK_FALSE(driver->isOpen());
        NOVA_CHECK_THROWS(driver->open("not-a-dsn"));
    }

    // ---- 8. band port par connect -> DbError (hang/crash nahi) ----
    {
        nova::MySqlDriver driver;
        NOVA_CHECK_THROWS(driver.open("mysql://root:secret@127.0.0.1:1/app"));
        NOVA_CHECK_FALSE(driver.isOpen());
        NOVA_CHECK_THROWS(driver.exec("SELECT 1"));

        nova::Connection db;
        NOVA_CHECK_THROWS(db.openDriver("mysql", "mysql://root:secret@127.0.0.1:1/app"));
        NOVA_CHECK_FALSE(db.isOpen());
        NOVA_CHECK_THROWS(db.openMySql("mysql://root:secret@127.0.0.1:1/app"));
    }

    // ---- 9. ssl-mode parsing (har value + ssl=1/0 + invalid) ----
    {
        const std::map<std::string, std::string> none;
        const nova::SslConfig def = nova::parseMySqlSslMode(none);
        NOVA_CHECK_STR_EQ(def.mode, "preferred");       // default
        NOVA_CHECK_TRUE(def.wantTls);
        NOVA_CHECK_FALSE(def.requireTls);
        NOVA_CHECK_FALSE(def.verifyPeer);

        auto mode = [](const std::string& value) {
            std::map<std::string, std::string> params;
            params["ssl-mode"] = value;
            return nova::parseMySqlSslMode(params);
        };

        const nova::SslConfig off = mode("DISABLED");
        NOVA_CHECK_FALSE(off.wantTls);
        NOVA_CHECK_FALSE(off.requireTls);

        const nova::SslConfig prefer = mode("PREFERRED");
        NOVA_CHECK_TRUE(prefer.wantTls);
        NOVA_CHECK_FALSE(prefer.requireTls);

        const nova::SslConfig required = mode("REQUIRED");
        NOVA_CHECK_TRUE(required.wantTls);
        NOVA_CHECK_TRUE(required.requireTls);
        NOVA_CHECK_FALSE(required.verifyPeer);

        const nova::SslConfig verifyCa = mode("VERIFY_CA");
        NOVA_CHECK_TRUE(verifyCa.requireTls);
        NOVA_CHECK_TRUE(verifyCa.verifyPeer);
        NOVA_CHECK_FALSE(verifyCa.verifyHost);

        const nova::SslConfig verifyId = mode("VERIFY_IDENTITY");
        NOVA_CHECK_TRUE(verifyId.requireTls);
        NOVA_CHECK_TRUE(verifyId.verifyPeer);
        NOVA_CHECK_TRUE(verifyId.verifyHost);

        NOVA_CHECK_TRUE(mode("required").requireTls);    // case-insensitive

        // ssl=1 / ssl=0 shortcut
        std::map<std::string, std::string> shortcut;
        shortcut["ssl"] = "1";
        NOVA_CHECK_TRUE(nova::parseMySqlSslMode(shortcut).requireTls);
        shortcut["ssl"] = "0";
        NOVA_CHECK_FALSE(nova::parseMySqlSslMode(shortcut).wantTls);

        // invalid -> DbError (value + allowed list)
        NOVA_CHECK_THROWS(mode("bogus"));
        std::string message;
        try {
            mode("nonsense");
        } catch (const nova::DbError& error) {
            message = error.what();
        }
        NOVA_CHECK_TRUE(message.find("nonsense") != std::string::npos);
        NOVA_CHECK_TRUE(message.find("VERIFY_IDENTITY") != std::string::npos);
    }

    // ---- 10. SSLRequest packet (32 bytes, CLIENT_SSL bit, koi auth data nahi) ----
    {
        const unsigned int caps = 0x0000820bu | nova::mysql::kClientSsl;
        const std::string packet = nova::mysql::sslRequestPacket(caps);
        NOVA_CHECK_EQ(packet.size(), static_cast<std::size_t>(32));
        NOVA_CHECK_EQ(static_cast<unsigned char>(packet[0]), static_cast<unsigned char>(caps & 0xff));
        NOVA_CHECK_TRUE((static_cast<unsigned char>(packet[1]) & 0x08) != 0);   // CLIENT_SSL (0x0800)
        NOVA_CHECK_EQ(static_cast<unsigned char>(packet[2]), static_cast<unsigned char>(0));
        NOVA_CHECK_EQ(static_cast<unsigned char>(packet[3]), static_cast<unsigned char>(0));
        // max packet 16 MB, charset 45, 23 filler bytes
        NOVA_CHECK_EQ(static_cast<unsigned char>(packet[4]), static_cast<unsigned char>(0));
        // 16 MB = 0x01000000 little-endian -> 00 00 00 01
        NOVA_CHECK_EQ(static_cast<unsigned char>(packet[5]), static_cast<unsigned char>(0));
        NOVA_CHECK_EQ(static_cast<unsigned char>(packet[6]), static_cast<unsigned char>(0));
        NOVA_CHECK_EQ(static_cast<unsigned char>(packet[7]), static_cast<unsigned char>(1));
        NOVA_CHECK_EQ(static_cast<unsigned char>(packet[8]), static_cast<unsigned char>(45));
        NOVA_CHECK_STR_EQ(packet.substr(9), std::string(23, '\0'));

        // capability check
        NOVA_CHECK_TRUE(nova::mysql::serverSupportsSsl(0x0000ffff));
        NOVA_CHECK_FALSE(nova::mysql::serverSupportsSsl(0x00000001));
        NOVA_CHECK_TRUE(nova::mysql::serverSupportsSsl(nova::mysql::kClientSsl));
    }

    // ---- 11. timeouts (defaults + override + invalid) ----
    {
        const nova::Timeouts defaults = nova::parseTimeouts({});
        NOVA_CHECK_EQ(defaults.connectMs, 10000);
        NOVA_CHECK_EQ(defaults.readMs, 0);
        NOVA_CHECK_EQ(defaults.writeMs, 0);

        std::map<std::string, std::string> params;
        params["connect_timeout"] = "5";
        params["read_timeout"] = "2";
        const nova::Timeouts tuned = nova::parseTimeouts(params);
        NOVA_CHECK_EQ(tuned.connectMs, 5000);
        NOVA_CHECK_EQ(tuned.readMs, 2000);

        std::map<std::string, std::string> bad;
        bad["read_timeout"] = "-1";
        NOVA_CHECK_THROWS(nova::parseTimeouts(bad));
    }

    // ---- 12. ssl-mode=REQUIRED: TLS off build me saaf DbError ----
    {
        bool threw = false;
        std::string message;
        try {
            nova::MySqlDriver driver;
            driver.open("mysql://root:secret@127.0.0.1:1/app?ssl-mode=REQUIRED");
        } catch (const nova::DbError& error) {
            threw = true;
            message = error.what();
        }
        NOVA_CHECK_TRUE(threw);
        if (!nova::tlsAvailable()) {
            NOVA_CHECK_TRUE(message.find("TLS support off") != std::string::npos);
        }
        // plaintext path (DISABLED / default PREFERRED) waise hi fail hota hai jaise pehle
        nova::MySqlDriver plain;
        NOVA_CHECK_THROWS(plain.open("mysql://root:secret@127.0.0.1:1/app?ssl-mode=DISABLED"));
        NOVA_CHECK_THROWS(plain.open("mysql://root:secret@127.0.0.1:1/app"));
    }

    // ---- 13. live smoke test (sirf NOVA_TEST_MYSQL_DSN set ho to) ----
    {
        const char* dsn = std::getenv("NOVA_TEST_MYSQL_DSN");
        if (dsn == nullptr || *dsn == '\0') {
            std::printf("SKIP: NOVA_TEST_MYSQL_DSN not set (no live MySQL server)\n");
        } else {
            nova::Connection db;
            db.openDriver("mysql", dsn);
            auto one = db.query("SELECT 1 AS one, 'ram' AS name");
            NOVA_CHECK_EQ(one.rowCount(), static_cast<std::size_t>(1));
            NOVA_CHECK_STR_EQ(one.row(0).getString("name"), "ram");
            db.close();
        }
    }
}
NOVA_TEST_END()
