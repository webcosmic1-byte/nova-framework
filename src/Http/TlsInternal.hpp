#pragma once

// Internal header — OpenSSL sirf nova ke andar use hota hai.
// Public headers me openssl ka koi include nahi aata (nlohmann ki tarah).

#include <cstddef>
#include <cstdint>
#include <string>

namespace nova {
namespace tls {

// Server-side TLS context (SSL_CTX ka wrapper)
struct Context;

// certificate + private key (PEM files) se server context banao.
// fail hone par nullptr aur error me reason.
Context* contextCreate(const std::string& certFile, const std::string& keyFile, std::string& error);
void contextDestroy(Context* ctx);

// Ek naye socket ke liye TLS connection (SSL ka wrapper)
struct Conn;

Conn* connCreate(Context* ctx, std::intptr_t fd);
void connDestroy(Conn* conn);

// return codes (sab functions):
//   > 0  -> kaam ho gaya (accept: 1, read/write: bytes)
//   0    -> connection band (peer ne close kiya)
//   -1   -> WANT_READ  (baad me phir try karo)
//   -2   -> WANT_WRITE (socket write-ready hone par phir try karo)
//   -3   -> error (connection band karo)
int connAccept(Conn* conn);
int connRead(Conn* conn, char* buf, int len);
int connWrite(Conn* conn, const char* buf, int len);
void connShutdown(Conn* conn);

// last OpenSSL error text (debug ke liye)
std::string lastError();

} // namespace tls
} // namespace nova
