// ============================================================
//  nova::pg — PostgreSQL wire protocol helpers (bina socket)
// ============================================================

#include <nova/Database/PgProtocol.hpp>

#include <nova/Crypto/Hmac.hpp>
#include <nova/Crypto/Md5.hpp>
#include <nova/Crypto/Pbkdf2.hpp>
#include <nova/Crypto/Sha256.hpp>

#include <cstdlib>
#include <cstring>

namespace nova {
namespace pg {

namespace {

const char* kBase64Chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64Encode(const std::string& bytes)
{
    std::string out;
    std::size_t i = 0;
    while (i + 2 < bytes.size()) {
        unsigned int v = (static_cast<unsigned char>(bytes[i]) << 16) |
                         (static_cast<unsigned char>(bytes[i + 1]) << 8) |
                         static_cast<unsigned char>(bytes[i + 2]);
        out.push_back(kBase64Chars[(v >> 18) & 63]);
        out.push_back(kBase64Chars[(v >> 12) & 63]);
        out.push_back(kBase64Chars[(v >> 6) & 63]);
        out.push_back(kBase64Chars[v & 63]);
        i += 3;
    }
    if (i + 1 == bytes.size()) {
        unsigned int v = static_cast<unsigned char>(bytes[i]) << 16;
        out.push_back(kBase64Chars[(v >> 18) & 63]);
        out.push_back(kBase64Chars[(v >> 12) & 63]);
        out.push_back('=');
        out.push_back('=');
    } else if (i + 2 == bytes.size()) {
        unsigned int v = (static_cast<unsigned char>(bytes[i]) << 16) |
                         (static_cast<unsigned char>(bytes[i + 1]) << 8);
        out.push_back(kBase64Chars[(v >> 18) & 63]);
        out.push_back(kBase64Chars[(v >> 12) & 63]);
        out.push_back(kBase64Chars[(v >> 6) & 63]);
        out.push_back('=');
    }
    return out;
}

std::string base64Decode(const std::string& text)
{
    std::string out;
    // unsigned accumulator + consumed bits ka mask: signed int par `<< 6`
    // overflow undefined behaviour tha (SCRAM salt jaise lambe input par).
    unsigned int buffer = 0;
    unsigned int bits = 0;
    for (char ch : text) {
        int value = -1;
        if (ch >= 'A' && ch <= 'Z') value = ch - 'A';
        else if (ch >= 'a' && ch <= 'z') value = ch - 'a' + 26;
        else if (ch >= '0' && ch <= '9') value = ch - '0' + 52;
        else if (ch == '+') value = 62;
        else if (ch == '/') value = 63;
        else if (ch == '=') break;
        if (value < 0) continue;
        buffer = (buffer << 6) | static_cast<unsigned int>(value);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<char>((buffer >> bits) & 0xff));
            buffer &= (bits == 0) ? 0u : ((1u << bits) - 1u);   // kharch ho chuke bits hatao
        }
    }
    return out;
}

std::string bytesOf(const std::vector<std::uint8_t>& data)
{
    return std::string(reinterpret_cast<const char*>(data.data()), data.size());
}

} // namespace

void putInt16(std::string& out, int value)
{
    out.push_back(static_cast<char>((value >> 8) & 0xff));
    out.push_back(static_cast<char>(value & 0xff));
}

void putInt32(std::string& out, std::int32_t value)
{
    const std::uint32_t v = static_cast<std::uint32_t>(value);
    out.push_back(static_cast<char>((v >> 24) & 0xff));
    out.push_back(static_cast<char>((v >> 16) & 0xff));
    out.push_back(static_cast<char>((v >> 8) & 0xff));
    out.push_back(static_cast<char>(v & 0xff));
}

std::int16_t readInt16(const std::string& buf, std::size_t pos)
{
    if (pos + 2 > buf.size()) return 0;
    return static_cast<std::int16_t>((static_cast<unsigned char>(buf[pos]) << 8) |
                                     static_cast<unsigned char>(buf[pos + 1]));
}

std::int32_t readInt32(const std::string& buf, std::size_t pos)
{
    if (pos + 4 > buf.size()) return 0;
    const std::uint32_t v = (static_cast<std::uint32_t>(static_cast<unsigned char>(buf[pos])) << 24) |
                            (static_cast<std::uint32_t>(static_cast<unsigned char>(buf[pos + 1])) << 16) |
                            (static_cast<std::uint32_t>(static_cast<unsigned char>(buf[pos + 2])) << 8) |
                            static_cast<std::uint32_t>(static_cast<unsigned char>(buf[pos + 3]));
    return static_cast<std::int32_t>(v);
}

std::string message(char type, const std::string& payload)
{
    std::string out;
    out.push_back(type);
    putInt32(out, static_cast<std::int32_t>(payload.size() + 4));
    out += payload;
    return out;
}

std::string startupMessage(const std::string& user, const std::string& database,
                           const std::map<std::string, std::string>& params)
{
    std::string body;
    putInt32(body, 196608);   // protocol 3.0
    body += "user";
    body.push_back('\0');
    body += user;
    body.push_back('\0');
    body += "database";
    body.push_back('\0');
    body += database;
    body.push_back('\0');
    for (const auto& pair : params) {
        body += pair.first;
        body.push_back('\0');
        body += pair.second;
        body.push_back('\0');
    }
    body.push_back('\0');
    std::string out;
    putInt32(out, static_cast<std::int32_t>(body.size() + 4));
    out += body;
    return out;
}

std::string md5Password(const std::string& password, const std::string& user,
                        const std::string& salt)
{
    const std::string inner = Md5::hex(password + user);
    return "md5" + Md5::hex(inner + salt);
}

std::string scramClientFirstBare(const std::string& user, const std::string& nonce)
{
    return "n=" + user + ",r=" + nonce;
}

ScramServerFirst parseScramServerFirst(const std::string& text)
{
    ScramServerFirst out;
    std::size_t start = 0;
    while (start <= text.size() && !text.empty()) {
        std::size_t comma = text.find(',', start);
        if (comma == std::string::npos) comma = text.size();
        const std::string part = text.substr(start, comma - start);
        if (part.size() > 2 && part[1] == '=') {
            const std::string value = part.substr(2);
            if (part[0] == 'r') out.nonce = value;
            else if (part[0] == 's') out.salt = base64Decode(value);
            else if (part[0] == 'i') out.iterations = std::atoi(value.c_str());
        }
        start = comma + 1;
    }
    return out;
}

ScramProof scramProof(const std::string& password, const std::string& clientFirstBare,
                      const std::string& serverFirst)
{
    const ScramServerFirst first = parseScramServerFirst(serverFirst);
    if (first.iterations <= 0 || first.salt.empty() || first.nonce.empty())
        throw DbError("postgres: malformed SCRAM server-first message");

    const std::vector<std::uint8_t> salted = Pbkdf2::derive(
        password, first.salt, static_cast<std::uint32_t>(first.iterations), 32,
        Pbkdf2::Hash::Sha256);
    const std::string saltedText = bytesOf(salted);

    const std::vector<std::uint8_t> clientKey = Hmac::sha256(saltedText, "Client Key");
    const std::string clientKeyText = bytesOf(clientKey);
    const Sha256::Digest stored = Sha256::digestOf(clientKeyText);
    const std::string storedBytes(reinterpret_cast<const char*>(stored.data()), stored.size());

    const std::string withoutProof = "c=biws,r=" + first.nonce;
    const std::string authMessage = clientFirstBare + "," + serverFirst + "," + withoutProof;

    const std::vector<std::uint8_t> clientSignature = Hmac::sha256(storedBytes, authMessage);
    std::string proof;
    proof.resize(clientKey.size());
    for (std::size_t i = 0; i < clientKey.size() && i < clientSignature.size(); ++i)
        proof[i] = static_cast<char>(clientKey[i] ^ clientSignature[i]);

    const std::vector<std::uint8_t> serverKey = Hmac::sha256(saltedText, "Server Key");
    const std::vector<std::uint8_t> serverSignature =
        Hmac::sha256(bytesOf(serverKey), authMessage);

    ScramProof out;
    out.clientFinal = withoutProof + ",p=" + base64Encode(proof);
    out.serverSignature = base64Encode(bytesOf(serverSignature));
    return out;
}

std::vector<ColumnDesc> parseRowDescription(const std::string& payload)
{
    std::vector<ColumnDesc> columns;
    if (payload.size() < 2) return columns;
    const int count = readInt16(payload, 0);
    std::size_t pos = 2;
    for (int i = 0; i < count && pos < payload.size(); ++i) {
        ColumnDesc column;
        const std::size_t end = payload.find('\0', pos);
        if (end == std::string::npos) break;
        column.name = payload.substr(pos, end - pos);
        pos = end + 1;
        // table oid(4) attr(2) type oid(4) typlen(2) typmod(4) format(2) = 18 bytes
        if (pos + 18 > payload.size()) break;
        column.typeOid = readInt32(payload, pos + 6);
        pos += 18;
        columns.push_back(column);
    }
    return columns;
}

std::vector<Value> parseDataRow(const std::string& payload, const std::vector<ColumnDesc>& columns)
{
    std::vector<Value> values;
    if (payload.size() < 2) return values;
    const int count = readInt16(payload, 0);
    std::size_t pos = 2;
    for (int i = 0; i < count; ++i) {
        if (pos + 4 > payload.size()) break;
        const std::int32_t length = readInt32(payload, pos);
        pos += 4;
        if (length < 0) {
            values.push_back(Value());
            continue;
        }
        if (pos + static_cast<std::size_t>(length) > payload.size())
            throw DbError("postgres: truncated DataRow");
        const std::string text = payload.substr(pos, static_cast<std::size_t>(length));
        pos += static_cast<std::size_t>(length);

        const std::int32_t oid = i < static_cast<int>(columns.size()) ? columns[i].typeOid : 25;
        switch (oid) {
        case 16:   // bool
            values.push_back(Value(text == "t" ? 1 : 0));
            break;
        case 20:
        case 21:
        case 23:
        case 26:   // int8 / int2 / int4 / oid
            values.push_back(Value(static_cast<long long>(std::strtoll(text.c_str(), nullptr, 10))));
            break;
        case 700:
        case 701:  // float4 / float8
            values.push_back(Value(std::strtod(text.c_str(), nullptr)));
            break;
        default:
            values.push_back(Value(text));
            break;
        }
    }
    return values;
}

long long commandTagChanges(const std::string& tag)
{
    const std::size_t space = tag.rfind(' ');
    if (space == std::string::npos || space + 1 >= tag.size()) return -1;
    const std::string tail = tag.substr(space + 1);
    for (char ch : tail) {
        if (ch < '0' || ch > '9') return -1;
    }
    return std::strtoll(tail.c_str(), nullptr, 10);
}

std::string errorMessage(const std::string& payload)
{
    std::string message;
    std::string sqlState;
    std::size_t pos = 0;
    while (pos < payload.size() && payload[pos] != '\0') {
        const char code = payload[pos++];
        const std::size_t end = payload.find('\0', pos);
        const std::string value = end == std::string::npos
                                      ? payload.substr(pos)
                                      : payload.substr(pos, end - pos);
        if (code == 'M') message = value;
        else if (code == 'C') sqlState = value;
        if (end == std::string::npos) break;
        pos = end + 1;
    }
    if (message.empty()) return "unknown server error";
    if (!sqlState.empty()) return message + " (SQLSTATE " + sqlState + ")";
    return message;
}

std::string translatePlaceholders(const std::string& sql)
{
    std::string out;
    out.reserve(sql.size() + 8);
    int index = 0;
    std::size_t i = 0;
    while (i < sql.size()) {
        const char ch = sql[i];
        if (ch == '\'' || ch == '"') {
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
            ++index;
            out.push_back('$');
            out += std::to_string(index);
            ++i;
            continue;
        }
        out.push_back(ch);
        ++i;
    }
    return out;
}

} // namespace pg
} // namespace nova
