// ============================================================
//  nova::Dsn — DSN parser (Postgres + MySQL)
// ============================================================

#include <nova/Database/Dsn.hpp>

#include <cctype>

namespace nova {

namespace {

int hexValue(char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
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
    if (sep == std::string::npos) throw DbError("invalid DSN '" + dsn + "'" + hint);

    Dsn out;
    out.scheme = dsn.substr(0, sep);
    if (out.scheme != expectedScheme)
        throw DbError("DSN scheme '" + out.scheme + "' is not '" + expectedScheme + "'" + hint);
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
    const std::size_t slash = rest.find('/');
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

} // namespace nova
