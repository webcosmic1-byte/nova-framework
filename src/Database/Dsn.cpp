// ============================================================
//  nova::Dsn — DSN parser (Postgres + MySQL)
// ============================================================

#include <nova/Database/Dsn.hpp>

#include <cctype>
#include <vector>

namespace nova {

namespace {

int hexValue(char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

// dsn me password chhupao: scheme://user:pass@host/db -> scheme://user:***@host/db
// (userinfo ke ':' se '@' tak ka hissa mask hota hai). Error message me
// plaintext password kabhi nahi jaana chahiye (logs me leak ho jaata hai).
std::string maskDsn(const std::string& dsn)
{
    const std::size_t schemeSep = dsn.find("://");
    const std::size_t from = schemeSep == std::string::npos ? 0 : schemeSep + 3;
    const std::size_t at = dsn.rfind('@');
    if (at == std::string::npos || at < from) return dsn;      // userinfo hi nahi
    const std::size_t colon = dsn.find(':', from);
    if (colon == std::string::npos || colon >= at) return dsn; // password hi nahi
    if (colon + 1 >= at) return dsn;                           // khaali password
    return dsn.substr(0, colon + 1) + "***" + dsn.substr(at);
}

} // namespace

std::string dsnDecode(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 2 < text.size()) {
            int hi = hexValue(text[i + 1]);
            int lo = hexValue(text[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>(hi * 16 + lo));
                i += 2;
                continue;
            }
        }
        out.push_back(text[i]);
    }
    return out;
}

Dsn parseDsn(const std::string& dsn, const std::string& expectedScheme, int defaultPort)
{
    const std::string hint = " (expected " + expectedScheme +
                             "://user:password@host:port/dbname)";
    const std::size_t sep = dsn.find("://");
    if (sep == std::string::npos) throw DbError("invalid DSN '" + maskDsn(dsn) + "'" + hint);

    Dsn out;
    out.scheme = dsn.substr(0, sep);
    if (out.scheme != expectedScheme)
        throw DbError("DSN scheme '" + maskDsn(out.scheme) + "' is not '" + expectedScheme + "'" + hint);
    out.port = defaultPort;

    std::string rest = dsn.substr(sep + 3);

    // ---- query params ----
    const std::size_t qmark = rest.find('?');
    if (qmark != std::string::npos) {
        std::string query = rest.substr(qmark + 1);
        rest = rest.substr(0, qmark);
        std::size_t start = 0;
        while (start <= query.size() && !query.empty()) {
            std::size_t amp = query.find('&', start);
            if (amp == std::string::npos) amp = query.size();
            std::string pair = query.substr(start, amp - start);
            if (!pair.empty()) {
                const std::size_t eq = pair.find('=');
                if (eq == std::string::npos) out.params[dsnDecode(pair)] = "";
                else out.params[dsnDecode(pair.substr(0, eq))] = dsnDecode(pair.substr(eq + 1));
            }
            start = amp + 1;
        }
    }

    // ---- /database ----
    // Authority (user:pass@host) ke andar wala '/' password ka hissa ho sakta
    // hai, isliye path separator sirf last '@' ke BAAD dhoondo.
    const std::size_t authorityAt = rest.rfind('@');
    const std::size_t pathFrom = authorityAt == std::string::npos ? 0 : authorityAt + 1;
    const std::size_t slash = rest.find('/', pathFrom);
    if (slash != std::string::npos) {
        out.database = dsnDecode(rest.substr(slash + 1));
        rest = rest.substr(0, slash);
    }

    // ---- user:password@host:port ----
    const std::size_t at = rest.rfind('@');
    std::string hostPort = rest;
    if (at != std::string::npos) {
        const std::string userInfo = rest.substr(0, at);
        hostPort = rest.substr(at + 1);
        const std::size_t colon = userInfo.find(':');
        if (colon == std::string::npos) {
            out.user = dsnDecode(userInfo);
        } else {
            out.user = dsnDecode(userInfo.substr(0, colon));
            out.password = dsnDecode(userInfo.substr(colon + 1));
        }
    }

    if (hostPort.empty()) throw DbError("invalid DSN: host is missing" + hint);

    // IPv6: [::1]:5432
    if (hostPort.front() == '[') {
        const std::size_t close = hostPort.find(']');
        if (close == std::string::npos) throw DbError("invalid DSN: bad IPv6 host" + hint);
        out.host = hostPort.substr(1, close - 1);
        const std::string tail = hostPort.substr(close + 1);
        if (!tail.empty()) {
            if (tail.front() != ':') throw DbError("invalid DSN: bad IPv6 host" + hint);
            hostPort = tail.substr(1);
        } else {
            hostPort.clear();
        }
    } else {
        const std::size_t colon = hostPort.find(':');
        if (colon != std::string::npos) {
            out.host = hostPort.substr(0, colon);
            hostPort = hostPort.substr(colon + 1);
        } else {
            out.host = hostPort;
            hostPort.clear();
        }
    }

    if (out.host.empty()) throw DbError("invalid DSN: host is missing" + hint);

    if (!hostPort.empty()) {
        int port = 0;
        for (char ch : hostPort) {
            if (!std::isdigit(static_cast<unsigned char>(ch)))
                throw DbError("invalid DSN: port '" + hostPort + "' is not a number");
            port = port * 10 + (ch - '0');
            if (port > 65535) throw DbError("invalid DSN: port '" + hostPort + "' is out of range");
        }
        if (port == 0) throw DbError("invalid DSN: port 0 is not valid");
        out.port = port;
    }

    return out;
}

// ============================================================
//  sslmode + timeouts
// ============================================================

namespace {

std::string lowerOf(const std::string& text)
{
    std::string out = text;
    for (char& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

std::string findParam(const std::map<std::string, std::string>& params, const char* key)
{
    auto it = params.find(key);
    return it == params.end() ? std::string() : it->second;
}

// "10" -> 10; khaali / galat -> DbError
int parseSecondsParam(const std::map<std::string, std::string>& params, const char* key,
                      int defaultSeconds)
{
    const std::string raw = findParam(params, key);
    if (raw.empty()) return defaultSeconds;
    int value = 0;
    for (char ch : raw) {
        if (!std::isdigit(static_cast<unsigned char>(ch)))
            throw DbError(std::string("invalid DSN param '") + key + "=" + raw +
                          "': seconds me ek non-negative number chahiye");
        value = value * 10 + (ch - '0');
        if (value > 86400)
            throw DbError(std::string("invalid DSN param '") + key + "=" + raw +
                          "': 86400 seconds se zyada allowed nahi");
    }
    return value;
}

} // namespace

bool isClientOnlyParam(const std::string& key)
{
    return key == "sslmode" || key == "ssl-mode" || key == "ssl" ||
           key == "connect_timeout" || key == "read_timeout" || key == "write_timeout";
}

SslConfig parsePgSslMode(const std::map<std::string, std::string>& params)
{
    const std::string allowed =
        "disable, allow, prefer, require, verify-ca, verify-full";
    const std::string raw = findParam(params, "sslmode");
    SslConfig out;
    out.mode = raw.empty() ? "prefer" : lowerOf(raw);

    if (out.mode == "disable") {
        // plaintext hi — kuch nahi badalta
    } else if (out.mode == "allow" || out.mode == "prefer") {
        out.wantTls = true;              // SSLRequest bhejo, 'N' aaye to plaintext chalega
    } else if (out.mode == "require") {
        out.wantTls = true;
        out.requireTls = true;           // encrypt, par certificate verify nahi (Neon isi ko maanta hai)
    } else if (out.mode == "verify-ca") {
        out.wantTls = true;
        out.requireTls = true;
        out.verifyPeer = true;
    } else if (out.mode == "verify-full") {
        out.wantTls = true;
        out.requireTls = true;
        out.verifyPeer = true;
        out.verifyHost = true;
    } else {
        throw DbError("invalid sslmode '" + raw + "' — allowed: " + allowed);
    }
    return out;
}

SslConfig parseMySqlSslMode(const std::map<std::string, std::string>& params)
{
    const std::string allowed =
        "DISABLED, PREFERRED, REQUIRED, VERIFY_CA, VERIFY_IDENTITY (ya ssl=0/1)";
    std::string raw = findParam(params, "ssl-mode");
    if (raw.empty()) raw = findParam(params, "sslmode");

    SslConfig out;
    if (raw.empty()) {
        const std::string shortcut = lowerOf(findParam(params, "ssl"));
        if (shortcut.empty()) raw = "PREFERRED";
        else if (shortcut == "1" || shortcut == "true" || shortcut == "on") raw = "REQUIRED";
        else if (shortcut == "0" || shortcut == "false" || shortcut == "off") raw = "DISABLED";
        else throw DbError("invalid ssl='" + shortcut + "' — allowed: 0, 1");
    }
    out.mode = lowerOf(raw);

    if (out.mode == "disabled") {
        // plaintext hi
    } else if (out.mode == "preferred") {
        out.wantTls = true;              // server CLIENT_SSL na de to plaintext
    } else if (out.mode == "required") {
        out.wantTls = true;
        out.requireTls = true;
    } else if (out.mode == "verify_ca") {
        out.wantTls = true;
        out.requireTls = true;
        out.verifyPeer = true;
    } else if (out.mode == "verify_identity") {
        out.wantTls = true;
        out.requireTls = true;
        out.verifyPeer = true;
        out.verifyHost = true;
    } else {
        throw DbError("invalid ssl-mode '" + raw + "' — allowed: " + allowed);
    }
    return out;
}

Timeouts parseTimeouts(const std::map<std::string, std::string>& params)
{
    Timeouts out;
    out.connectMs = parseSecondsParam(params, "connect_timeout", 10) * 1000;
    out.readMs = parseSecondsParam(params, "read_timeout", 0) * 1000;
    out.writeMs = parseSecondsParam(params, "write_timeout", 0) * 1000;
    return out;
}

} // namespace nova
