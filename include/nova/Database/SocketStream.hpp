#pragma once

// ============================================================
//  nova::SocketStream — ek patli TCP socket layer (POSIX + Windows)
//
//  Sirf Database ke wire-protocol drivers (Postgres/MySQL) ke liye andar
//  use hota hai. Blocking connect with timeout, optional read/write
//  timeouts, aur optional TLS (OpenSSL) — NOVA_HAS_TLS ke saath.
//
//  OpenSSL ke headers yahan include NAHI hote (SSL* opaque `void*` rehta hai),
//  taaki user ke public headers me openssl na aaye.
// ============================================================

#include <cstddef>
#include <string>

namespace nova {

// Build me TLS (OpenSSL) hai ya nahi — NOVA_HAS_TLS ke hisaab se.
bool tlsAvailable();

class SocketStream {
public:
    SocketStream() = default;
    ~SocketStream();

    SocketStream(const SocketStream&) = delete;
    SocketStream& operator=(const SocketStream&) = delete;

    // Fail -> nova::DbError ("connect failed ..."). timeoutMs <= 0 = koi limit nahi.
    void connect(const std::string& host, int port, int timeoutMs = 5000);
    void close();
    bool isOpen() const;

    // Read/write timeouts (ms, 0 = no limit). connect() ke baad bhi set ho sakte hain.
    void setTimeouts(int readMs, int writeMs);

    // TLS handshake (client). TLS support build me na ho to clear DbError.
    // verifyPeer -> certificate chain check; verifyHost -> hostname bhi match.
    void startTls(const std::string& host, bool verifyPeer, bool verifyHost);
    bool isTls() const;

    void write(const void* data, std::size_t size);
    void write(const std::string& data) { write(data.data(), data.size()); }
    void readExact(void* data, std::size_t size);
    std::string readExact(std::size_t size);

private:
    // Socket par data aane/jaane ka intezaar (select). timeoutMs <= 0 = no limit.
    void waitFor(bool forWrite, int timeoutMs, const char* what);

#ifdef _WIN32
    unsigned long long handle_ = ~0ull;   // INVALID_SOCKET
#else
    int fd_ = -1;
#endif

    void* ssl_ = nullptr;        // SSL*   (NOVA_HAS_TLS ke bina NULL hi rehta hai)
    void* sslCtx_ = nullptr;     // SSL_CTX*
    int readTimeoutMs_ = 0;
    int writeTimeoutMs_ = 0;
};

} // namespace nova
