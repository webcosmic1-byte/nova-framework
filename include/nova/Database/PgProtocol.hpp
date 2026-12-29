#pragma once

// ============================================================
//  nova::pg — PostgreSQL wire protocol v3 ke pure helpers
//
//  Ye sab bina socket ke chalte hain (isliye unit-test ho sakte hain):
//  message framing, startup message, MD5/SCRAM-SHA-256 auth ke hisse,
//  RowDescription/DataRow parsing, CommandComplete tag aur `?` -> `$n`
//  placeholder translation.
//
//  Big-endian sab kuch (Postgres ka network byte order).
// ============================================================

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <nova/Database/Dsn.hpp>
#include <nova/Database/Value.hpp>

namespace nova {
namespace pg {

// ---- raw bytes (big-endian) ----
void putInt16(std::string& out, int value);
void putInt32(std::string& out, std::int32_t value);
std::int16_t readInt16(const std::string& buf, std::size_t pos);
std::int32_t readInt32(const std::string& buf, std::size_t pos);

// Ek pura message: [type][int32 length][payload]  (length me khud 4 bhi ginta hai)
std::string message(char type, const std::string& payload);

// Startup message: [int32 length][196608][user\0][database\0][key\0value\0]...\0
std::string startupMessage(const std::string& user, const std::string& database,
                           const std::map<std::string, std::string>& params = {});

// ---- auth ----
// "md5" + md5(md5(password + user) + salt) — salt exactly 4 bytes.
std::string md5Password(const std::string& password, const std::string& user,
                        const std::string& salt);

// "n=" + user + ",r=" + nonce  (client-first-message-bare)
std::string scramClientFirstBare(const std::string& user, const std::string& nonce);

// Server-first message parse: r=<nonce>,s=<b64 salt>,i=<iterations>
struct ScramServerFirst {
    std::string nonce;
    std::string salt;        // raw bytes
    int iterations = 0;
};
ScramServerFirst parseScramServerFirst(const std::string& text);

// SCRAM-SHA-256: client-final ka proof + server ka signature nikaalo.
struct ScramProof {
    std::string clientFinal;    // "c=biws,r=...,p=<proof>"
    std::string serverSignature; // base64 (verify karne ke liye)
};
ScramProof scramProof(const std::string& password, const std::string& clientFirstBare,
                      const std::string& serverFirst);

// ---- result parsing ----
struct ColumnDesc {
    std::string name;
    std::int32_t typeOid = 25;   // 25 = text
};

// RowDescription ('T') payload
std::vector<ColumnDesc> parseRowDescription(const std::string& payload);

// DataRow ('D') payload -> values (typeOid ke hisaab se int/double/text)
std::vector<Value> parseDataRow(const std::string& payload, const std::vector<ColumnDesc>& columns);

// "INSERT 0 3" -> 3, "UPDATE 5" -> 5, "SELECT 2" -> 2, warna -1
long long commandTagChanges(const std::string& tag);

// ErrorResponse ('E') payload -> "message (SQLSTATE xxxxx)"
std::string errorMessage(const std::string& payload);

// ---- SQL ----
// `?` ko $1..$n me badlo. String literal ('..'), quoted identifier (".."),
// -- line comment aur /* */ block comment ke andar kuch nahi badalta.
std::string translatePlaceholders(const std::string& sql);

} // namespace pg
} // namespace nova
