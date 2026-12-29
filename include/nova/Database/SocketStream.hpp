#pragma once

// ============================================================
//  nova::SocketStream — ek patli TCP socket layer (POSIX + Windows)
//
//  Sirf Database ke wire-protocol drivers (Postgres/MySQL) ke liye andar
//  use hota hai. Blocking connect with timeout; koi TLS nahi.
// ============================================================

#include <cstddef>
#include <string>

namespace nova {

class SocketStream {
public:
    SocketStream() = default;
    ~SocketStream();

    SocketStream(const SocketStream&) = delete;
    SocketStream& operator=(const SocketStream&) = delete;

    // Fail -> nova::DbError ("connect failed ...")
    void connect(const std::string& host, int port, int timeoutMs = 5000);
    void close();
    bool isOpen() const;

    void write(const void* data, std::size_t size);
    void write(const std::string& data) { write(data.data(), data.size()); }
    void readExact(void* data, std::size_t size);
    std::string readExact(std::size_t size);

private:
#ifdef _WIN32
    unsigned long long handle_ = ~0ull;   // INVALID_SOCKET
#else
    int fd_ = -1;
#endif
};

} // namespace nova
