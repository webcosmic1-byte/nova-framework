#pragma once

// ============================================================
//  nova::mysql — MySQL client/server protocol ke pure helpers
//
//  Socket ke bina chalne wale hisse (unit-test ke liye):
//  length-encoded integers, handshake v10 parse, OK/ERR/EOF packet parse,
//  mysql_native_password / caching_sha2_password scramble, aur text-protocol
//  ke liye literal escaping + `?` binding.
//
//  Sab little-endian.
// ============================================================

#include <cstdint>
#include <string>
#include <vector>

#include <nova/Database/Dsn.hpp>
#include <nova/Database/Value.hpp>

namespace nova {
namespace mysql {

// ---- length-encoded integer ----
void putLenEncInt(std::string& out, std::uint64_t value);
bool readLenEncInt(const std::string& buf, std::size_t& pos, std::uint64_t& out);

// ---- handshake v10 ----
struct Handshake {
    int protocolVersion = 0;
    std::string serverVersion;
    std::uint32_t connectionId = 0;
    std::uint32_t capabilities = 0;
    std::string authPluginData;   // 20 bytes (part1 + part2)
    std::string authPlugin;       // "mysql_native_password" / "caching_sha2_password"
    std::uint8_t charset = 0;
    std::uint16_t status = 0;
};
Handshake parseHandshake(const std::string& payload);

struct OkPacket {
    std::uint64_t affectedRows = 0;
    std::uint64_t lastInsertId = 0;
    std::uint16_t status = 0;
    std::uint16_t warnings = 0;
};
struct ErrPacket {
    int code = 0;
    std::string sqlState;
    std::string message;
};

bool isOkPacket(const std::string& payload);
bool isErrPacket(const std::string& payload);
bool isEofPacket(const std::string& payload);   // 0xfe aur payload < 9 bytes

OkPacket parseOkPacket(const std::string& payload);
ErrPacket parseErrPacket(const std::string& payload);

// ---- auth ----
// mysql_native_password: SHA1(pw) XOR SHA1(scramble + SHA1(SHA1(pw))) — 20 bytes
std::string nativePasswordScramble(const std::string& password, const std::string& scramble);
// caching_sha2_password fast path: XOR(SHA256(pw), SHA256(SHA256(SHA256(pw)) + scramble)) — 32 bytes
std::string cachingSha2Scramble(const std::string& password, const std::string& scramble);

// ---- SQL ----
// Text protocol me bind params nahi hote, isliye value ko properly escaped
// literal banake SQL me daalte hain (MySQL manual ke rules ke hisaab se).
std::string escapeString(const std::string& text);   // bina quotes ke, escape kiya hua
std::string quoteLiteral(const std::string& text);   // '...'
std::string valueToLiteral(const Value& value);      // NULL / 42 / 3.5 / 'text'
std::string bindParams(const std::string& sql, const std::vector<Value>& params);
std::size_t placeholderCount(const std::string& sql);

} // namespace mysql
} // namespace nova
