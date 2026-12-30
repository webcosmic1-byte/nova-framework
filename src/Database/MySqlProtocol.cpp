// ============================================================
//  nova::mysql — MySQL protocol helpers (bina socket)
// ============================================================

#include <nova/Database/MySqlProtocol.hpp>

#include <nova/Crypto/Sha1.hpp>
#include <nova/Crypto/Sha256.hpp>
#include <nova/Database/DbError.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace nova {
namespace mysql {

namespace {

std::string readNullString(const std::string& buf, std::size_t& pos)
{
    const std::size_t end = buf.find('\0', pos);
    if (end == std::string::npos) {
        const std::string out = buf.substr(pos);
        pos = buf.size();
        return out;
    }
    const std::string out = buf.substr(pos, end - pos);
    pos = end + 1;
    return out;
}

std::uint64_t readFixed(const std::string& buf, std::size_t pos, int bytes)
{
    std::uint64_t value = 0;
    for (int i = 0; i < bytes; ++i) {
        if (pos + static_cast<std::size_t>(i) >= buf.size()) break;
        value |= static_cast<std::uint64_t>(static_cast<unsigned char>(buf[pos + i])) << (8 * i);
    }
    return value;
}

} // namespace

void putLenEncInt(std::string& out, std::uint64_t value)
{
    if (value < 251) {
        out.push_back(static_cast<char>(value));
    } else if (value < 0x10000) {
        out.push_back(static_cast<char>(0xfc));
        out.push_back(static_cast<char>(value & 0xff));
        out.push_back(static_cast<char>((value >> 8) & 0xff));
    } else if (value < 0x1000000) {
        out.push_back(static_cast<char>(0xfd));
        for (int i = 0; i < 3; ++i) out.push_back(static_cast<char>((value >> (8 * i)) & 0xff));
    } else {
        out.push_back(static_cast<char>(0xfe));
        for (int i = 0; i < 8; ++i) out.push_back(static_cast<char>((value >> (8 * i)) & 0xff));
    }
}

bool readLenEncInt(const std::string& buf, std::size_t& pos, std::uint64_t& out)
{
    if (pos >= buf.size()) return false;
    const unsigned char first = static_cast<unsigned char>(buf[pos++]);
    if (first < 251) {
        out = first;
        return true;
    }
    if (first == 0xfb) return false;    // NULL (0xfb) ya kuch aur
    int bytes = 0;
    if (first == 0xfc) bytes = 2;
    else if (first == 0xfd) bytes = 3;
    else if (first == 0xfe) bytes = 8;
    else return false;
    if (pos + static_cast<std::size_t>(bytes) > buf.size()) return false;
    out = readFixed(buf, pos, bytes);
    pos += static_cast<std::size_t>(bytes);
    return true;
}

Handshake parseHandshake(const std::string& payload)
{
    Handshake out;
    if (payload.size() < 2) throw DbError("mysql: handshake packet is too short");
    std::size_t pos = 0;
    out.protocolVersion = static_cast<unsigned char>(payload[pos++]);
    out.serverVersion = readNullString(payload, pos);
    if (pos + 4 > payload.size()) return out;
    out.connectionId = static_cast<std::uint32_t>(readFixed(payload, pos, 4));
    pos += 4;
    std::string part1;
    if (pos + 8 <= payload.size()) {
        part1 = payload.substr(pos, 8);
        pos += 8;
    } else {
        part1 = payload.substr(pos);
        pos = payload.size();
    }
    if (pos < payload.size()) pos += 1;   // filler
    if (pos + 2 > payload.size()) {
        out.authPluginData = part1;
        return out;
    }
    const std::uint32_t capLow = static_cast<std::uint32_t>(readFixed(payload, pos, 2));
    pos += 2;
    std::uint32_t capHigh = 0;
    std::string part2;
    std::size_t part2Length = 0;
    if (pos < payload.size()) {
        out.charset = static_cast<std::uint8_t>(payload[pos++]);
        if (pos + 2 <= payload.size()) {
            out.status = static_cast<std::uint16_t>(readFixed(payload, pos, 2));
            pos += 2;
        }
        if (pos + 2 <= payload.size()) {
            capHigh = static_cast<std::uint32_t>(readFixed(payload, pos, 2));
            pos += 2;
        }
        if (pos < payload.size()) {
            part2Length = static_cast<unsigned char>(payload[pos++]);
        }
        if (pos + 10 <= payload.size()) pos += 10;   // reserved
        if (part2Length > 8 && pos < payload.size()) {
            const std::size_t want = part2Length - 8;
            const std::size_t take = std::min(want, payload.size() - pos);
            part2 = payload.substr(pos, take);
            pos += take;
        }
        if (pos < payload.size()) out.authPlugin = readNullString(payload, pos);
    }
    out.capabilities = capLow | (capHigh << 16);
    while (!part2.empty() && part2.back() == '\0') part2.pop_back();
    out.authPluginData = part1 + part2;
    return out;
}

bool isOkPacket(const std::string& payload) { return !payload.empty() && payload[0] == '\0'; }

bool isErrPacket(const std::string& payload)
{
    return !payload.empty() && static_cast<unsigned char>(payload[0]) == 0xff;
}

bool isEofPacket(const std::string& payload)
{
    return payload.size() < 9 && !payload.empty() &&
           static_cast<unsigned char>(payload[0]) == 0xfe;
}

OkPacket parseOkPacket(const std::string& payload)
{
    OkPacket out;
    if (payload.empty()) return out;
    std::size_t pos = 1;
    std::uint64_t value = 0;
    if (readLenEncInt(payload, pos, value)) out.affectedRows = value;
    if (readLenEncInt(payload, pos, value)) out.lastInsertId = value;
    if (pos + 2 <= payload.size()) {
        out.status = static_cast<std::uint16_t>(readFixed(payload, pos, 2));
        pos += 2;
    }
    if (pos + 2 <= payload.size()) out.warnings = static_cast<std::uint16_t>(readFixed(payload, pos, 2));
    return out;
}

ErrPacket parseErrPacket(const std::string& payload)
{
    ErrPacket out;
    if (payload.size() < 3) {
        out.message = "malformed error packet";
        return out;
    }
    std::size_t pos = 1;
    out.code = static_cast<int>(readFixed(payload, pos, 2));
    pos += 2;
    if (pos < payload.size() && payload[pos] == '#') {
        if (pos + 6 <= payload.size()) out.sqlState = payload.substr(pos + 1, 5);
        pos += 6;
    }
    if (pos <= payload.size()) out.message = payload.substr(pos);
    return out;
}

std::string nativePasswordScramble(const std::string& password, const std::string& scramble)
{
    if (password.empty()) return std::string();
    const Sha1::Digest stage1 = Sha1::digestOf(password);
    const Sha1::Digest stage2 = Sha1::digestOf(
        std::string(reinterpret_cast<const char*>(stage1.data()), stage1.size()));
    Sha1 hasher;
    hasher.update(scramble);
    hasher.update(reinterpret_cast<const char*>(stage2.data()), stage2.size());
    const Sha1::Digest mask = hasher.digest();
    std::string out;
    out.resize(stage1.size());
    for (std::size_t i = 0; i < stage1.size(); ++i)
        out[i] = static_cast<char>(stage1[i] ^ mask[i]);
    return out;
}

std::string cachingSha2Scramble(const std::string& password, const std::string& scramble)
{
    if (password.empty()) return std::string();
    const Sha256::Digest stage1 = Sha256::digestOf(password);
    const std::string stage1Text(reinterpret_cast<const char*>(stage1.data()), stage1.size());
    const Sha256::Digest stage2 = Sha256::digestOf(stage1Text);
    const std::string stage2Text(reinterpret_cast<const char*>(stage2.data()), stage2.size());

    Sha256 hasher;
    hasher.update(stage2Text);
    hasher.update(scramble);
    const Sha256::Digest mask = hasher.digest();

    std::string out;
    out.resize(stage1.size());
    for (std::size_t i = 0; i < stage1.size(); ++i)
        out[i] = static_cast<char>(stage1[i] ^ mask[i]);
    return out;
}

std::string escapeString(const std::string& text)
{
    std::string out;
    out.reserve(text.size() + 8);
    for (char ch : text) {
        switch (ch) {
        case '\0': out += "\\0"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\\': out += "\\\\"; break;
        // Quote ko `''` se escape karo (backslash ke bajaye) — ye MySQL ke
        // dono modes me safe hai, NO_BACKSLASH_ESCAPES me bhi.
        case '\'': out += "''"; break;
        case '"': out += "\\\""; break;
        case '\x1a': out += "\\Z"; break;
        default: out.push_back(ch); break;
        }
    }
    return out;
}

std::string quoteLiteral(const std::string& text) { return "'" + escapeString(text) + "'"; }

std::string valueToLiteral(const Value& value)
{
    switch (value.type()) {
    case Value::Type::Null: return "NULL";
    case Value::Type::Int: return std::to_string(value.toInt());
    case Value::Type::Double: {
        char buffer[64];
        std::snprintf(buffer, sizeof(buffer), "%.17g", value.toDouble());
        std::string text(buffer);
        if (text.find('.') == std::string::npos && text.find('e') == std::string::npos &&
            text.find('E') == std::string::npos && text.find("inf") == std::string::npos &&
            text.find("nan") == std::string::npos)
            text += ".0";
        return text;
    }
    case Value::Type::Text: return quoteLiteral(value.toText());
    case Value::Type::Blob: {
        const std::vector<unsigned char>& blob = value.toBlob();
        const std::string raw(reinterpret_cast<const char*>(blob.data()), blob.size());
        return quoteLiteral(raw);
    }
    }
    return "NULL";
}

std::size_t placeholderCount(const std::string& sql)
{
    std::size_t count = 0;
    std::size_t i = 0;
    while (i < sql.size()) {
        const char ch = sql[i];
        if (ch == '\'' || ch == '"' || ch == '`') {
            ++i;
            while (i < sql.size()) {
                if (sql[i] == ch) {
                    if (i + 1 < sql.size() && sql[i + 1] == ch) {
                        i += 2;
                        continue;
                    }
                    ++i;
                    break;
                }
                ++i;
            }
            continue;
        }
        if (ch == '-' && i + 1 < sql.size() && sql[i + 1] == '-') {
            while (i < sql.size() && sql[i] != '\n') ++i;
            continue;
        }
        if (ch == '/' && i + 1 < sql.size() && sql[i + 1] == '*') {
            i += 2;
            while (i + 1 < sql.size() && !(sql[i] == '*' && sql[i + 1] == '/')) ++i;
            i = std::min(i + 2, sql.size());
            continue;
        }
        if (ch == '?') ++count;
        ++i;
    }
    return count;
}

std::string bindParams(const std::string& sql, const std::vector<Value>& params)
{
    const std::size_t total = placeholderCount(sql);
    if (params.size() < total)
        throw DbError("mysql: query has " + std::to_string(total) + " placeholder(s) but " +
                      std::to_string(params.size()) + " parameter(s) were given");
    if (params.size() > total)
        throw DbError("mysql: query has " + std::to_string(total) + " placeholder(s) but " +
                      std::to_string(params.size()) + " parameter(s) were given");

    std::string out;
    out.reserve(sql.size() + params.size() * 8);
    std::size_t used = 0;
    std::size_t i = 0;
    while (i < sql.size()) {
        const char ch = sql[i];
        if (ch == '\'' || ch == '"' || ch == '`') {
            out.push_back(ch);
            ++i;
            while (i < sql.size()) {
                out.push_back(sql[i]);
                if (sql[i] == ch) {
                    if (i + 1 < sql.size() && sql[i + 1] == ch) {
                        out.push_back(sql[i + 1]);
                        i += 2;
                        continue;
                    }
                    ++i;
                    break;
                }
                ++i;
            }
            continue;
        }
        if (ch == '-' && i + 1 < sql.size() && sql[i + 1] == '-') {
            while (i < sql.size() && sql[i] != '\n') out.push_back(sql[i++]);
            continue;
        }
        if (ch == '/' && i + 1 < sql.size() && sql[i + 1] == '*') {
            out += "/*";
            i += 2;
            while (i + 1 < sql.size() && !(sql[i] == '*' && sql[i + 1] == '/')) out.push_back(sql[i++]);
            if (i + 1 < sql.size()) {
                out += "*/";
                i += 2;
            } else {
                while (i < sql.size()) out.push_back(sql[i++]);
            }
            continue;
        }
        if (ch == '?') {
            out += valueToLiteral(params[used++]);
            ++i;
            continue;
        }
        out.push_back(ch);
        ++i;
    }
    return out;
}

} // namespace mysql
} // namespace nova
