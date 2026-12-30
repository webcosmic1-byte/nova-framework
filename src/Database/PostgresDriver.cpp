// ============================================================
//  nova::PostgresDriver — PostgreSQL v3 wire protocol (TCP socket)
// ============================================================

#include <nova/Database/PostgresDriver.hpp>

#include <nova/Database/DbError.hpp>

#include <cstdlib>
#include <random>

namespace nova {

namespace {

std::string pgValueText(const Value& value)
{
    switch (value.type()) {
    case Value::Type::Null: return std::string();
    case Value::Type::Int: return std::to_string(value.toInt());
    case Value::Type::Double: {
        char buffer[64];
        std::snprintf(buffer, sizeof(buffer), "%.17g", value.toDouble());
        return std::string(buffer);
    }
    case Value::Type::Text: return value.toText();
    case Value::Type::Blob: {
        // bytea ka text format: \x<hex>
        static const char* hex = "0123456789abcdef";
        const std::vector<unsigned char>& blob = value.toBlob();
        std::string out = "\\x";
        for (unsigned char byte : blob) {
            out.push_back(hex[(byte >> 4) & 0x0f]);
            out.push_back(hex[byte & 0x0f]);
        }
        return out;
    }
    }
    return std::string();
}

// open() ke dauraan kuch bhi throw ho to TCP socket band kar do (fd leak na ho)
struct CloseOnFailure {
    SocketStream& sock;
    bool& ready;
    ~CloseOnFailure()
    {
        if (!ready) sock.close();
    }
};

std::string randomNonce(std::size_t length)
{
    static const char* alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    std::random_device device;
    std::mt19937 engine(device());
    std::uniform_int_distribution<int> pick(0, 61);
    std::string out;
    for (std::size_t i = 0; i < length; ++i) out.push_back(alphabet[pick(engine)]);
    return out;
}

} // namespace

namespace pg {

std::string sslRequest()
{
    std::string out;
    pg::putInt32(out, 8);            // length: khud + code
    pg::putInt32(out, 80877103);     // SSLRequest code
    return out;
}

} // namespace pg

PostgresDriver::~PostgresDriver() { close(); }

void PostgresDriver::sendMessage(char type, const std::string& payload)
{
    sock_.write(pg::message(type, payload));
}

std::string PostgresDriver::readMessage(char& type)
{
    const std::string head = sock_.readExact(5);
    type = head[0];
    const std::int32_t length = pg::readInt32(head, 1);
    if (length < 4) throw DbError("postgres: bad message length from server");
    return sock_.readExact(static_cast<std::size_t>(length - 4));
}

void PostgresDriver::drainUntilReady()
{
    char type = 0;
    while (true) {
        const std::string payload = readMessage(type);
        if (type == 'Z') return;
    }
}

void PostgresDriver::open(const std::string& dsn)
{
    close();

    const Dsn parsed = parseDsn(dsn, "postgres", 5432);
    SslConfig ssl = parsePgSslMode(parsed.params);
    const Timeouts timeouts = parseTimeouts(parsed.params);

    // TLS maanga hai par build me OpenSSL hi nahi -> require+ par saaf error,
    // prefer/allow plaintext par (jaise pehle chalta tha).
    if (ssl.wantTls && !tlsAvailable()) {
        if (ssl.requireTls)
            throw DbError("postgres: sslmode=" + ssl.mode +
                          " — TLS support off hai (NOVA_ENABLE_TLS=ON se build karo)");
        ssl.wantTls = false;
    }

    sock_.connect(parsed.host, parsed.port, timeouts.connectMs);
    sock_.setTimeouts(timeouts.readMs, timeouts.writeMs);
    // Kuch bhi throw ho to TCP socket band kar do (fd leak na ho)
    CloseOnFailure guard{sock_, ready_};

    // ---- SSLRequest negotiation (PostgreSQL ka "SSL handshake": ek byte) ----
    if (ssl.wantTls) {
        sock_.write(pg::sslRequest());
        const std::string reply = sock_.readExact(1);
        if (reply[0] == 'S') {
            sock_.startTls(parsed.host, ssl.verifyPeer, ssl.verifyHost);
        } else if (reply[0] == 'N') {
            if (ssl.requireTls) {
                sock_.close();
                throw DbError("postgres: server ne SSL refuse kiya (sslmode=" + ssl.mode + ")");
            }
            // allow/prefer -> plaintext continue, jaise pehle chalta tha
        } else {
            sock_.close();
            throw DbError("postgres: SSLRequest ka unexpected jawab");
        }
    }

    scramUser_ = parsed.user;
    scramStarted_ = false;
    scramNonce_.clear();
    scramClientFirstBare_.clear();

    // sslmode / timeouts client-side hain — server ko startup params me nahi bhejne.
    std::map<std::string, std::string> params;
    for (const auto& pair : parsed.params)
        if (!isClientOnlyParam(pair.first)) params[pair.first] = pair.second;
    sock_.write(pg::startupMessage(parsed.user, parsed.database, params));

    // Password wahi auth ke waqt chahiye — parsed ko member me rakhne ke bajaye
    // authenticate() ko password de dete hain.
    const std::string password = parsed.password;

    pg::ScramProof scramProof;
    bool scramProofValid = false;

    char type = 0;
    while (true) {
        const std::string payload = readMessage(type);
        if (type == 'R') {
            const std::int32_t code = pg::readInt32(payload, 0);
            if (code == 0) {
                continue;                       // AuthenticationOk
            } else if (code == 3) {             // cleartext password
                sendMessage('p', password + std::string(1, '\0'));
            } else if (code == 5) {             // MD5
                const std::string salt = payload.substr(4, 4);
                sendMessage('p', pg::md5Password(password, parsed.user, salt) + std::string(1, '\0'));
            } else if (code == 10) {            // SASL
                std::string chosen;
                std::size_t pos = 4;
                while (pos < payload.size() && payload[pos] != '\0') {
                    const std::size_t end = payload.find('\0', pos);
                    if (end == std::string::npos) break;
                    const std::string mechanism = payload.substr(pos, end - pos);
                    if (chosen.empty() && mechanism == "SCRAM-SHA-256") chosen = mechanism;
                    pos = end + 1;
                }
                if (chosen.empty())
                    throw DbError("postgres: server offered no supported SASL mechanism "
                                  "(only SCRAM-SHA-256 is supported)");
                scramNonce_ = randomNonce(24);
                scramClientFirstBare_ = pg::scramClientFirstBare(parsed.user, scramNonce_);
                scramStarted_ = true;
                const std::string clientFirst = "n,," + scramClientFirstBare_;
                std::string body = chosen;
                body.push_back('\0');
                pg::putInt32(body, static_cast<std::int32_t>(clientFirst.size()));
                body += clientFirst;
                sendMessage('p', body);
            } else if (code == 11) {            // SASLContinue
                if (!scramStarted_) throw DbError("postgres: unexpected SASL continue");
                const std::string serverFirst = payload.substr(4);
                scramProof = pg::scramProof(password, scramClientFirstBare_, serverFirst);
                scramProofValid = true;
                sendMessage('p', scramProof.clientFinal);
            } else if (code == 12) {            // SASLFinal
                // SCRAM ka mutual authentication: server apni signature `v=` bhejta
                // hai. Isko verify kiye bina MITM password jaane bina bhi exchange
                // poora kar sakta hai.
                if (!scramProofValid)
                    throw DbError("postgres: unexpected SASL final");
                const std::string serverFinal = payload.substr(4);
                if (serverFinal.compare(0, 2, "v=") != 0)
                    throw DbError("postgres: SASL authentication failed: " + serverFinal);
                std::string serverSignature = serverFinal.substr(2);
                const std::size_t nul = serverSignature.find('\0');
                if (nul != std::string::npos) serverSignature.resize(nul);
                if (serverSignature != scramProof.serverSignature)
                    throw DbError("postgres: server signature verification failed");
                continue;
            } else {
                throw DbError("postgres: unsupported authentication method (code " +
                              std::to_string(code) + ")");
            }
        } else if (type == 'E') {
            throw DbError("postgres: " + pg::errorMessage(payload));
        } else if (type == 'Z') {
            break;
        }
        // 'S' (ParameterStatus), 'K' (BackendKeyData), 'N' (Notice) — ignore
    }

    ready_ = true;
    changes_ = 0;
    lastChanges_ = 0;
}

void PostgresDriver::close()
{
    if (sock_.isOpen()) {
        try {
            sendMessage('X', std::string());   // Terminate
        } catch (...) {
            // connection pehle hi toot chuka ho to koi baat nahi
        }
        sock_.close();
    }
    ready_ = false;
}

void PostgresDriver::simpleQuery(const std::string& sql, ResultSet* out, bool trackChanges)
{
    if (!isOpen()) throw DbError("postgres: connection is not open");

    sendMessage('Q', sql + std::string(1, '\0'));

    std::vector<pg::ColumnDesc> columns;
    std::vector<std::vector<Value>> rows;
    std::string error;
    long long changes = -1;

    char type = 0;
    while (true) {
        const std::string payload = readMessage(type);
        if (type == 'T') {
            columns = pg::parseRowDescription(payload);
        } else if (type == 'D') {
            rows.push_back(pg::parseDataRow(payload, columns));
        } else if (type == 'C') {
            std::string tag = payload;
            while (!tag.empty() && tag.back() == '\0') tag.pop_back();
            const long long parsed = pg::commandTagChanges(tag);
            if (parsed >= 0) changes = parsed;
        } else if (type == 'E') {
            error = pg::errorMessage(payload);
        } else if (type == 'Z') {
            break;
        }
    }

    if (!error.empty()) throw DbError("postgres: " + error);

    if (trackChanges && changes >= 0) {
        changes_ = changes;
        lastChanges_ = changes;
    }

    if (out != nullptr) {
        std::vector<std::string> names;
        names.reserve(columns.size());
        for (const pg::ColumnDesc& column : columns) names.push_back(column.name);
        *out = ResultSet(std::move(names), std::move(rows));
    }
}

ResultSet PostgresDriver::extendedQuery(const std::string& sql, const std::vector<Value>& params,
                                        std::vector<pg::ColumnDesc>* columnsOut)
{
    if (!isOpen()) throw DbError("postgres: connection is not open");

    std::string parse;
    parse.push_back('\0');              // unnamed statement
    parse += sql;
    parse.push_back('\0');
    pg::putInt16(parse, 0);             // parameter type count (server khud infer karega)
    sendMessage('P', parse);

    std::string bind;
    bind.push_back('\0');               // unnamed portal
    bind.push_back('\0');               // unnamed statement
    pg::putInt16(bind, 0);              // result formats: sab text
    pg::putInt16(bind, static_cast<int>(params.size()));
    for (const Value& value : params) {
        if (value.isNull()) {
            pg::putInt32(bind, -1);
        } else {
            const std::string text = pgValueText(value);
            pg::putInt32(bind, static_cast<std::int32_t>(text.size()));
            bind += text;
        }
    }
    pg::putInt16(bind, 0);              // result column formats: sab text
    sendMessage('B', bind);

    std::string describe;
    describe.push_back('P');
    describe.push_back('\0');
    sendMessage('D', describe);

    std::string execute;
    execute.push_back('\0');
    pg::putInt32(execute, 0);
    sendMessage('E', execute);

    sendMessage('S', std::string());    // Sync

    std::vector<pg::ColumnDesc> columns;
    std::vector<std::vector<Value>> rows;
    std::string error;
    long long changes = -1;

    char type = 0;
    while (true) {
        const std::string payload = readMessage(type);
        if (type == 'T') {
            columns = pg::parseRowDescription(payload);
        } else if (type == 'D') {
            rows.push_back(pg::parseDataRow(payload, columns));
        } else if (type == 'C') {
            std::string tag = payload;
            while (!tag.empty() && tag.back() == '\0') tag.pop_back();
            const long long parsed = pg::commandTagChanges(tag);
            if (parsed >= 0) changes = parsed;
        } else if (type == 'E') {
            error = pg::errorMessage(payload);
        } else if (type == 'Z') {
            break;
        }
    }

    if (!error.empty()) throw DbError("postgres: " + error);
    if (changes >= 0) {
        changes_ = changes;
        lastChanges_ = changes;
    }

    if (columnsOut != nullptr) *columnsOut = columns;

    std::vector<std::string> names;
    names.reserve(columns.size());
    for (const pg::ColumnDesc& column : columns) names.push_back(column.name);
    return ResultSet(std::move(names), std::move(rows));
}

void PostgresDriver::exec(const std::string& sql)
{
    if (!isOpen()) throw DbError("postgres: connection is not open");
    simpleQuery(sql, nullptr);
}

ResultSet PostgresDriver::query(const std::string& sql, const std::vector<Value>& params)
{
    if (!isOpen()) throw DbError("postgres: connection is not open");
    if (params.empty()) {
        ResultSet result;
        simpleQuery(sql, &result);
        return result;
    }
    return extendedQuery(pg::translatePlaceholders(sql), params, nullptr);
}

long long PostgresDriver::lastInsertId() const
{
    if (!isOpen()) return 0;
    auto* self = const_cast<PostgresDriver*>(this);
    try {
        ResultSet result;
        // Best effort: usi session ka last sequence value (INSERT ke baad).
        self->simpleQuery("SELECT LASTVAL()", &result, false);
        if (result.rowCount() > 0) return result.row(0).getInt(0);
    } catch (const std::exception&) {
        // koi sequence use hi nahi hui to LASTVAL() error deta hai -> 0
    }
    return 0;
}

void PostgresDriver::begin() { exec("BEGIN"); }
void PostgresDriver::commit() { exec("COMMIT"); }
void PostgresDriver::rollback() { exec("ROLLBACK"); }
void PostgresDriver::savepoint(const std::string& name) { exec("SAVEPOINT " + validateSavepointName(name)); }
void PostgresDriver::releaseSavepoint(const std::string& name) { exec("RELEASE SAVEPOINT " + validateSavepointName(name)); }
void PostgresDriver::rollbackTo(const std::string& name) { exec("ROLLBACK TO SAVEPOINT " + validateSavepointName(name)); }

// ============================================================
//  PgStatement — extended query protocol par bana prepared statement
// ============================================================

namespace {

class PgStatement : public Statement {
public:
    PgStatement(PostgresDriver& driver, std::string sql)
        : driver_(driver), token_(driver.lifetimeToken()), sql_(std::move(sql))
    {
        prepareOnServer();
    }

    void bind(std::size_t index, const Value& value) override
    {
        if (index < 1 || index > bindings_.size())
            throw DbError("postgres: parameter index " + std::to_string(index) +
                          " is out of range (1.." + std::to_string(bindings_.size()) + ")");
        bindings_[index - 1] = value;
    }

    bool step() override
    {
        requireDriver();
        if (!executed_) {
            ResultSet result = driver_.extendedQuery(sql_, bindings_, nullptr);
            rows_.clear();
            for (std::size_t i = 0; i < result.rowCount(); ++i) rows_.push_back(result.values(i));
            changes_ = driver_.lastChanges();
            index_ = 0;
            executed_ = true;
        }
        if (index_ >= rows_.size()) {
            current_.clear();
            return false;
        }
        current_ = rows_[index_++];
        return true;
    }

    const std::vector<Value>& row() const override { return current_; }

    std::vector<std::string> columns() const override { return columns_; }

    void reset() override
    {
        bindings_.assign(bindings_.size(), Value());
        rows_.clear();
        current_.clear();
        index_ = 0;
        executed_ = false;
    }

    std::size_t parameterCount() const override { return bindings_.size(); }

    long long changes() const override { return changes_; }

private:
    void requireDriver() const
    {
        if (token_.expired())
            throw DbError("postgres: statement's connection is closed", 0, sql_);
    }

    void prepareOnServer()
    {
        if (!driver_.isOpen()) throw DbError("postgres: connection is not open");

        std::string parse;
        parse.push_back('\0');
        parse += sql_;
        parse.push_back('\0');
        pg::putInt16(parse, 0);
        driver_.sendMessage('P', parse);

        std::string describe;
        describe.push_back('S');
        describe.push_back('\0');
        driver_.sendMessage('D', describe);
        driver_.sendMessage('S', std::string());   // Sync

        std::size_t paramCount = 0;
        std::string error;
        char type = 0;
        while (true) {
            const std::string payload = driver_.readMessage(type);
            if (type == 't') {
                paramCount = static_cast<std::size_t>(pg::readInt16(payload, 0));
            } else if (type == 'T') {
                const std::vector<pg::ColumnDesc> columns = pg::parseRowDescription(payload);
                columns_.clear();
                for (const pg::ColumnDesc& column : columns) columns_.push_back(column.name);
            } else if (type == 'E') {
                error = pg::errorMessage(payload);
            } else if (type == 'Z') {
                break;
            }
        }
        if (!error.empty()) throw DbError("postgres: " + error);
        bindings_.assign(paramCount, Value());
    }

    PostgresDriver& driver_;
    std::weak_ptr<int> token_;
    std::string sql_;
    std::vector<Value> bindings_;
    std::vector<std::string> columns_;
    std::vector<std::vector<Value>> rows_;
    std::vector<Value> current_;
    std::size_t index_ = 0;
    long long changes_ = 0;
    bool executed_ = false;
};

} // namespace

std::unique_ptr<Statement> PostgresDriver::prepare(const std::string& sql)
{
    if (!isOpen()) throw DbError("postgres: connection is not open");
    return std::unique_ptr<Statement>(new PgStatement(*this, pg::translatePlaceholders(sql)));
}

} // namespace nova
