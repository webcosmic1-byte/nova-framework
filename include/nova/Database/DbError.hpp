#pragma once

#include <stdexcept>
#include <string>

namespace nova {

// ============================================================
//  nova::DbError — Database module ka ek hi error type
//
//  SQLite ka raw result code (SQLITE_ERROR, SQLITE_BUSY, ...) saath me
//  aata hai, taaki caller ko pata chale kya gadbad hui:
//
//      try {
//          conn.exec("INSERT INTO t (nope) VALUES (1)");
//      } catch (const nova::DbError& e) {
//          e.code();      // 1  (SQLITE_ERROR)
//          e.sql();       // "INSERT INTO t (nope) VALUES (1)"
//          e.what();      // "no such column: nope"
//      }
//
//  Code 0 ka matlab: ye error SQLite se nahi, Nova ke apne check se aaya
//  (jaise "connection band hai", "bind index galat").
// ============================================================
class DbError : public std::runtime_error {
public:
    explicit DbError(const std::string& message, int code = 0, const std::string& sql = "");

    // SQLite result code (0 = Nova ka apna error, SQLite se nahi)
    int code() const noexcept;

    // Jis SQL par error aayi (khaali ho sakti hai)
    const std::string& sql() const noexcept;

private:
    int code_;
    std::string sql_;
};

} // namespace nova
