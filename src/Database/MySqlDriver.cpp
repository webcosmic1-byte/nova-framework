// ============================================================
//  nova::MySqlDriver — MySQL client/server protocol (TCP socket)
//
//  Text protocol: COM_QUERY -> column count -> column definitions ->
//  rows (length-encoded strings) -> EOF. Params `?` ki jagah escaped
//  literal jaate hain (nova::mysql::bindParams).
// ============================================================

#include <nova/Database/MySqlDriver.hpp>

#include <nova/Database/DbError.hpp>

#include <algorithm>
#include <cstdio>

namespace nova {

namespace {

constexpr unsigned char kComQuit = 0x01;
constexpr unsigned char kComQuery = 0x03;

constexpr unsigned int kClientLongPassword = 0x00000001;
constexpr unsigned int kClientLongFlag = 0x00000004;
constexpr unsigned int kClientConnectWithDb = 0x00000008;
constexpr unsigned int kClientProtocol41 = 0x00000200;
constexpr unsigned int kClientTransactions = 0x00002000;
constexpr unsigned int kClientSecureConnection = 0x00008000;
constexpr unsigned int kClientPluginAuth = 0x00080000;

// open() ke dauraan kuch bhi throw ho to socket band kar do (fd leak na ho)
struct CloseOnFailure {
    SocketStream& sock;
    bool& ready;
    ~CloseOnFailure()
    {
        if (!ready) sock.close();
    }
};

std::string readLenEncString(const std::string& buf, std::size_t& pos)
{
    std::uint64_t length = 0;
    if (!mysql::readLenEncInt(buf, pos, length)) return std::string();
    if (pos + length > buf.size()) length = buf.size() - pos;
    std::string out = buf.substr(pos, static_cast<std::size_t>(length));
    pos += static_cast<std::size_t>(length);
    return out;
}

std::string authResponse(const std::string& plugin, const std::string& password,
                         const std::string& scramble)
{
    if (plugin == "caching_sha2_password") return mysql::cachingSha2Scramble(password, scramble);
    return mysql::nativePasswordScramble(password, scramble);
}

} // namespace

namespace mysql {

std::string sslRequestPacket(std::uint32_t capabilities)
{
    std::string out;
    out.push_back(static_cast<char>(capabilities & 0xff));
    out.push_back(static_cast<char>((capabilities >> 8) & 0xff));
    out.push_back(static_cast<char>((capabilities >> 16) & 0xff));
    out.push_back(static_cast<char>((capabilities >> 24) & 0xff));
    out.push_back(static_cast<char>(0x00));   // max packet: 16 MB (little-endian 0x01000000)
    out.push_back(static_cast<char>(0x00));
    out.push_back(static_cast<char>(0x00));
    out.push_back(static_cast<char>(0x01));
    out.push_back(static_cast<char>(45));     // utf8mb4_general_ci
    out.append(23, '\0');                    // filler — koi auth data nahi
    return out;                               // 32 bytes
}

bool serverSupportsSsl(std::uint32_t serverCapabilities)
{
    return (serverCapabilities & kClientSsl) != 0;
}

} // namespace mysql

MySqlDriver::~MySqlDriver() { close(); }

void MySqlDriver::writePacket(const std::string& payload)
{
    std::size_t offset = 0;
    std::size_t chunk = 0;
    do {
        chunk = std::min<std::size_t>(payload.size() - offset, 0xffffff);
        std::string head;
        head.push_back(static_cast<char>(chunk & 0xff));
        head.push_back(static_cast<char>((chunk >> 8) & 0xff));
        head.push_back(static_cast<char>((chunk >> 16) & 0xff));
        head.push_back(static_cast<char>(sequence_++));
        sock_.write(head);
        if (chunk > 0) sock_.write(payload.data() + offset, chunk);
        offset += chunk;
        // Payload ka size 0xffffff ka exact multiple ho to protocol ke hisaab se
        // ek extra khaali packet chahiye, warna server baaki data ka intezaar
        // karta rehta hai (hang).
    } while (offset < payload.size() || chunk == 0xffffff);
}

std::string MySqlDriver::readPacket()
{
    std::string payload;
    while (true) {
        const std::string head = sock_.readExact(4);
        std::size_t length = static_cast<unsigned char>(head[0]) |
                             (static_cast<std::size_t>(static_cast<unsigned char>(head[1])) << 8) |
                             (static_cast<std::size_t>(static_cast<unsigned char>(head[2])) << 16);
        sequence_ = static_cast<unsigned char>(head[3] + 1);
        if (length > 0) payload += sock_.readExact(length);
        if (length < 0xffffff) break;
    }
    return payload;
}

void MySqlDriver::open(const std::string& dsn)
{
    close();

    const Dsn parsed = parseDsn(dsn, "mysql", 3306);
    SslConfig ssl = parseMySqlSslMode(parsed.params);
    const Timeouts timeouts = parseTimeouts(parsed.params);

    // TLS maanga hai par build me OpenSSL hi nahi -> REQUIRED+ par saaf error,
    // PREFERRED plaintext par (jaise pehle chalta tha).
    if (ssl.wantTls && !tlsAvailable()) {
        if (ssl.requireTls)
            throw DbError("mysql: ssl-mode=" + ssl.mode +
                          " — TLS support off hai (NOVA_ENABLE_TLS=ON se build karo)");
        ssl.wantTls = false;
    }

    sock_.connect(parsed.host, parsed.port, timeouts.connectMs);
    sock_.setTimeouts(timeouts.readMs, timeouts.writeMs);
    CloseOnFailure guard{sock_, ready_};
    handshake(parsed, ssl);
    ready_ = true;
    changes_ = 0;
    lastInsertId_ = 0;

    // Backslash escaping par depend karne ke bajaye sql_mode se
    // NO_BACKSLASH_ESCAPES hata do (warna `\'` escape hi nahi rehta).
    try {
        exec("SET SESSION sql_mode = REPLACE(@@sql_mode,'NO_BACKSLASH_ESCAPES','')");
    } catch (const DbError&) {
        // purana/limited server ise reject kar sakta hai — upar wala `''`
        // escaping tab bhi safe rehta hai, isliye connect fail nahi karte.
    }
}

void MySqlDriver::handshake(const Dsn& dsn, const SslConfig& ssl)
{
    sequence_ = 0;
    const std::string hello = readPacket();
    if (mysql::isErrPacket(hello)) {
        const mysql::ErrPacket err = mysql::parseErrPacket(hello);
        throw DbError("mysql: " + err.message + " (errno " + std::to_string(err.code) + ")");
    }

    const mysql::Handshake server = mysql::parseHandshake(hello);
    if (server.protocolVersion != 10)
        throw DbError("mysql: unsupported protocol version " +
                      std::to_string(server.protocolVersion));

    std::string plugin = server.authPlugin.empty() ? "mysql_native_password" : server.authPlugin;
    const std::string scramble = server.authPluginData;

    // kClientMultiResults advertise nahi karte: runQuery() sirf pehla result
    // set padhta hai, baaki packets socket me pade reh jaate (desync).
    unsigned int capabilities = kClientLongPassword | kClientLongFlag | kClientProtocol41 |
                                kClientTransactions | kClientSecureConnection |
                                kClientPluginAuth;
    if (!dsn.database.empty()) capabilities |= kClientConnectWithDb;
    capabilities &= server.capabilities != 0 ? server.capabilities : capabilities;

    // ---- TLS chahiye? server ke paas CLIENT_SSL hai? ----
    bool tls = false;
    if (ssl.wantTls) {
        if (mysql::serverSupportsSsl(server.capabilities)) {
            tls = true;
            capabilities |= mysql::kClientSsl;
        } else if (ssl.requireTls) {
            throw DbError("mysql: server CLIENT_SSL support nahi karta (ssl-mode=" + ssl.mode + ")");
        }
    }

    std::string auth = authResponse(plugin, dsn.password, scramble);

    std::string response;
    response.push_back(static_cast<char>(capabilities & 0xff));
    response.push_back(static_cast<char>((capabilities >> 8) & 0xff));
    response.push_back(static_cast<char>((capabilities >> 16) & 0xff));
    response.push_back(static_cast<char>((capabilities >> 24) & 0xff));
    response.push_back(static_cast<char>(0x00));   // max packet: 16 MB (0x01000000)
    response.push_back(static_cast<char>(0x00));
    response.push_back(static_cast<char>(0x00));
    response.push_back(static_cast<char>(0x01));
    response.push_back(static_cast<char>(45));     // utf8mb4_general_ci
    response.append(23, '\0');
    response += dsn.user;
    response.push_back('\0');
    response.push_back(static_cast<char>(auth.size()));
    response += auth;
    // Sirf wahi fields bhejo jo server ne advertise kiye hain — warna packet
    // ka tail server ko unexpected milega (auth fail / protocol error).
    if ((capabilities & kClientConnectWithDb) != 0 && !dsn.database.empty()) {
        response += dsn.database;
        response.push_back('\0');
    }
    if ((capabilities & kClientPluginAuth) != 0) {
        response += plugin;
        response.push_back('\0');
    }

    if (tls) {
        // SSLRequest (seq 1, 32 bytes, bina auth data) -> TLS handshake ->
        // asli handshake response (seq 2) TLS ke andar.
        sequence_ = 1;
        writePacket(mysql::sslRequestPacket(capabilities));
        sock_.startTls(dsn.host, ssl.verifyPeer, ssl.verifyHost);
        sequence_ = 2;
    } else {
        sequence_ = 1;
    }
    writePacket(response);

    // ---- server ka jawab: OK / ERR / AuthSwitch / AuthMoreData ----
    for (int guard = 0; guard < 8; ++guard) {
        const std::string packet = readPacket();
        if (packet.empty()) throw DbError("mysql: empty packet during authentication");

        const unsigned char first = static_cast<unsigned char>(packet[0]);
        if (first == 0x00) return;                     // OK
        if (first == 0xff) {
            const mysql::ErrPacket err = mysql::parseErrPacket(packet);
            throw DbError("mysql: authentication failed: " + err.message + " (errno " +
                          std::to_string(err.code) + ")");
        }
        if (first == 0xfe) {                           // AuthSwitchRequest
            std::size_t pos = 1;
            const std::size_t end = packet.find('\0', pos);
            plugin = end == std::string::npos ? std::string() : packet.substr(pos, end - pos);
            std::string data = end == std::string::npos ? std::string() : packet.substr(end + 1);
            while (!data.empty() && data.back() == '\0') data.pop_back();
            if (plugin != "mysql_native_password" && plugin != "caching_sha2_password")
                throw DbError("mysql: unsupported auth plugin '" + plugin + "'");
            writePacket(authResponse(plugin, dsn.password, data));
            continue;
        }
        if (first == 0x01) {                           // AuthMoreData
            const unsigned char status = packet.size() > 1 ? static_cast<unsigned char>(packet[1]) : 0;
            if (plugin == "caching_sha2_password") {
                if (status == 3) continue;             // fast auth ok -> agla packet OK
                throw DbError("mysql: caching_sha2_password needs full authentication, which "
                              "requires a secure channel (TLS) — not supported by this driver");
            }
            continue;
        }
        throw DbError("mysql: unexpected packet during authentication");
    }
    throw DbError("mysql: authentication did not finish");
}

void MySqlDriver::close()
{
    if (sock_.isOpen()) {
        try {
            sequence_ = 0;
            writePacket(std::string(1, static_cast<char>(kComQuit)));
        } catch (...) {
            // connection pehle hi band ho to koi baat nahi
        }
        sock_.close();
    }
    ready_ = false;
}

ResultSet MySqlDriver::runQuery(const std::string& sql)
{
    if (!isOpen()) throw DbError("mysql: connection is not open");

    sequence_ = 0;
    writePacket(std::string(1, static_cast<char>(kComQuery)) + sql);

    const std::string first = readPacket();
    if (mysql::isErrPacket(first)) {
        const mysql::ErrPacket err = mysql::parseErrPacket(first);
        throw DbError("mysql: " + err.message + " (errno " + std::to_string(err.code) + ")");
    }
    if (mysql::isOkPacket(first)) {
        const mysql::OkPacket ok = mysql::parseOkPacket(first);
        changes_ = static_cast<long long>(ok.affectedRows);
        lastInsertId_ = static_cast<long long>(ok.lastInsertId);
        return ResultSet();
    }
    if (!first.empty() && static_cast<unsigned char>(first[0]) == 0xfb)
        throw DbError("mysql: LOCAL INFILE is not supported");

    std::size_t pos = 0;
    std::uint64_t columnCount = 0;
    if (!mysql::readLenEncInt(first, pos, columnCount))
        throw DbError("mysql: malformed result set header");

    std::vector<std::string> names;
    for (std::uint64_t i = 0; i < columnCount; ++i) {
        const std::string definition = readPacket();
        if (mysql::isErrPacket(definition)) {
            const mysql::ErrPacket err = mysql::parseErrPacket(definition);
            throw DbError("mysql: " + err.message + " (errno " + std::to_string(err.code) + ")");
        }
        std::size_t p = 0;
        readLenEncString(definition, p);   // catalog
        readLenEncString(definition, p);   // schema
        readLenEncString(definition, p);   // table
        readLenEncString(definition, p);   // org_table
        names.push_back(readLenEncString(definition, p));   // name
    }

    std::string eof = readPacket();
    if (!mysql::isEofPacket(eof)) {
        if (mysql::isErrPacket(eof)) {
            const mysql::ErrPacket err = mysql::parseErrPacket(eof);
            throw DbError("mysql: " + err.message + " (errno " + std::to_string(err.code) + ")");
        }
    }

    std::vector<std::vector<Value>> rows;
    while (true) {
        const std::string packet = readPacket();
        if (mysql::isErrPacket(packet)) {
            const mysql::ErrPacket err = mysql::parseErrPacket(packet);
            throw DbError("mysql: " + err.message + " (errno " + std::to_string(err.code) + ")");
        }
        if (mysql::isEofPacket(packet)) break;

        std::vector<Value> row;
        std::size_t p = 0;
        for (std::uint64_t i = 0; i < columnCount; ++i) {
            if (p < packet.size() && static_cast<unsigned char>(packet[p]) == 0xfb) {
                ++p;
                row.push_back(Value());
                continue;
            }
            row.push_back(Value(readLenEncString(packet, p)));
        }
        rows.push_back(std::move(row));
    }

    return ResultSet(std::move(names), std::move(rows));
}

void MySqlDriver::exec(const std::string& sql)
{
    if (!isOpen()) throw DbError("mysql: connection is not open");
    runQuery(sql);
}

ResultSet MySqlDriver::query(const std::string& sql, const std::vector<Value>& params)
{
    if (!isOpen()) throw DbError("mysql: connection is not open");
    return runQuery(mysql::bindParams(sql, params));
}

void MySqlDriver::begin() { exec("START TRANSACTION"); }
void MySqlDriver::commit() { exec("COMMIT"); }
void MySqlDriver::rollback() { exec("ROLLBACK"); }
void MySqlDriver::savepoint(const std::string& name) { exec("SAVEPOINT " + validateSavepointName(name)); }
void MySqlDriver::releaseSavepoint(const std::string& name) { exec("RELEASE SAVEPOINT " + validateSavepointName(name)); }
void MySqlDriver::rollbackTo(const std::string& name) { exec("ROLLBACK TO SAVEPOINT " + validateSavepointName(name)); }

// ============================================================
//  MySqlStatement — text protocol par bana prepared statement
// ============================================================

namespace {

class MySqlStatement : public Statement {
public:
    MySqlStatement(MySqlDriver& driver, std::string sql)
        : driver_(driver), token_(driver.lifetimeToken()), sql_(std::move(sql)),
          bindings_(mysql::placeholderCount(sql_)), index_(0), changes_(0)
    {
    }

    void bind(std::size_t index, const Value& value) override
    {
        if (index < 1 || index > bindings_.size())
            throw DbError("mysql: parameter index " + std::to_string(index) +
                          " is out of range (1.." + std::to_string(bindings_.size()) + ")");
        bindings_[index - 1] = value;
    }

    bool step() override
    {
        requireDriver();
        if (!executed_) {
            result_ = driver_.runQuery(mysql::bindParams(sql_, bindings_));
            changes_ = driver_.changes();
            index_ = 0;
            executed_ = true;
        }
        if (index_ >= result_.rowCount()) {
            current_.clear();
            return false;
        }
        current_ = result_.values(index_++);
        return true;
    }

    const std::vector<Value>& row() const override { return current_; }

    std::vector<std::string> columns() const override
    {
        // Query lazily step() par chalti hai — column naam maangne par
        // execute kar do, warna pehle step se pehle khaali list milti thi.
        if (!executed_) {
            const_cast<MySqlStatement*>(this)->runOnce();
        }
        return result_.columnNames();
    }

    void reset() override
    {
        bindings_.assign(bindings_.size(), Value());
        result_.clear();
        current_.clear();
        index_ = 0;
        executed_ = false;
    }

    std::size_t parameterCount() const override { return bindings_.size(); }

    long long changes() const override { return changes_; }

private:
    void requireDriver() const
    {
        // Driver pehle mar gaya ho (Connection close/destroy) to dangling
        // reference par call karne ke bajaye saaf error do.
        if (token_.expired())
            throw DbError("mysql: statement's connection is closed", 0, sql_);
    }

    void runOnce()
    {
        requireDriver();
        if (executed_) return;
        result_ = driver_.runQuery(mysql::bindParams(sql_, bindings_));
        changes_ = driver_.changes();
        index_ = 0;
        executed_ = true;
    }

    MySqlDriver& driver_;
    std::weak_ptr<int> token_;
    std::string sql_;
    std::vector<Value> bindings_;
    ResultSet result_;
    std::vector<Value> current_;
    std::size_t index_;
    long long changes_;
    bool executed_ = false;
};

} // namespace

std::unique_ptr<Statement> MySqlDriver::prepare(const std::string& sql)
{
    if (!isOpen()) throw DbError("mysql: connection is not open");
    return std::unique_ptr<Statement>(new MySqlStatement(*this, sql));
}

} // namespace nova
