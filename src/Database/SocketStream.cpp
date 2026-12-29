// ============================================================
//  nova::SocketStream — blocking TCP socket (POSIX + Winsock) + optional TLS
// ============================================================

#include <nova/Database/SocketStream.hpp>

#include <nova/Database/DbError.hpp>

#include <algorithm>
#include <cstring>

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#else
#  include <cerrno>
#  include <fcntl.h>
#  include <netdb.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <sys/types.h>
#  include <unistd.h>
#endif

#if defined(NOVA_HAS_TLS)
#  include <openssl/err.h>
#  include <openssl/ssl.h>
#  include <openssl/x509v3.h>
#endif

namespace nova {

#ifdef _WIN32
using NativeSocket = SOCKET;
static constexpr NativeSocket kInvalidSocket = INVALID_SOCKET;
#else
using NativeSocket = int;
static constexpr NativeSocket kInvalidSocket = -1;
#endif

namespace {

void closeNative(NativeSocket s)
{
#ifdef _WIN32
    closesocket(s);
#else
    ::close(s);
#endif
}

void setNonBlocking(NativeSocket s, bool on)
{
#ifdef _WIN32
    u_long mode = on ? 1 : 0;
    ioctlsocket(s, FIONBIO, &mode);
#else
    int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0) return;
    if (on) flags |= O_NONBLOCK;
    else flags &= ~O_NONBLOCK;
    fcntl(s, F_SETFL, flags);
#endif
}

#if defined(NOVA_HAS_TLS)
// OpenSSL ki last error string (khaali ho to fallback).
std::string tlsLastError(const char* fallback)
{
    const unsigned long code = ERR_get_error();
    if (code == 0) return std::string(fallback);
    char buf[256];
    ERR_error_string_n(code, buf, sizeof(buf));
    return std::string(buf);
}

// "db.example.com" / "::1" / "10.0.0.5" — IP ho to X509_VERIFY_PARAM_set1_ip_asc.
bool looksLikeIp(const std::string& host)
{
    if (host.find(':') != std::string::npos) return true;   // IPv6
    bool digitsAndDots = !host.empty();
    for (char ch : host) {
        if (ch != '.' && (ch < '0' || ch > '9')) {
            digitsAndDots = false;
            break;
        }
    }
    return digitsAndDots;
}
#endif

} // namespace

bool tlsAvailable()
{
#if defined(NOVA_HAS_TLS)
    return true;
#else
    return false;
#endif
}

SocketStream::~SocketStream() { close(); }

bool SocketStream::isOpen() const
{
#ifdef _WIN32
    return handle_ != ~0ull;
#else
    return fd_ >= 0;
#endif
}

bool SocketStream::isTls() const { return ssl_ != nullptr; }

void SocketStream::setTimeouts(int readMs, int writeMs)
{
    readTimeoutMs_ = readMs > 0 ? readMs : 0;
    writeTimeoutMs_ = writeMs > 0 ? writeMs : 0;
}

void SocketStream::close()
{
#if defined(NOVA_HAS_TLS)
    if (ssl_ != nullptr) {
        SSL_free(static_cast<SSL*>(ssl_));
        ssl_ = nullptr;
    }
    if (sslCtx_ != nullptr) {
        SSL_CTX_free(static_cast<SSL_CTX*>(sslCtx_));
        sslCtx_ = nullptr;
    }
#else
    ssl_ = nullptr;
    sslCtx_ = nullptr;
#endif
#ifdef _WIN32
    if (handle_ != ~0ull) {
        closeNative(static_cast<NativeSocket>(handle_));
        handle_ = ~0ull;
    }
#else
    if (fd_ >= 0) {
        closeNative(fd_);
        fd_ = -1;
    }
#endif
}

void SocketStream::connect(const std::string& host, int port, int timeoutMs)
{
    close();

    const std::string where = host + ":" + std::to_string(port);

#ifdef _WIN32
    static bool wsaReady = false;
    if (!wsaReady) {
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
            throw DbError("socket: WSAStartup failed");
        wsaReady = true;
    }
#endif

    struct addrinfo hints;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo* result = nullptr;
    const std::string portText = std::to_string(port);
    if (getaddrinfo(host.c_str(), portText.c_str(), &hints, &result) != 0 || result == nullptr)
        throw DbError("connect failed: cannot resolve host '" + where + "'");

    std::string lastError = "unknown error";
    NativeSocket connected = kInvalidSocket;

    for (struct addrinfo* entry = result; entry != nullptr; entry = entry->ai_next) {
        NativeSocket s = ::socket(entry->ai_family, entry->ai_socktype, entry->ai_protocol);
        if (s == kInvalidSocket) continue;

        setNonBlocking(s, true);
        int rc = ::connect(s, entry->ai_addr, static_cast<int>(entry->ai_addrlen));
        bool ok = (rc == 0);
        if (!ok) {
#ifdef _WIN32
            int err = WSAGetLastError();
            bool inProgress = (err == WSAEWOULDBLOCK || err == WSAEINPROGRESS || err == WSAEINVAL);
#else
            bool inProgress = (errno == EINPROGRESS);
#endif
            if (inProgress) {
                fd_set writable;
                FD_ZERO(&writable);
                FD_SET(s, &writable);
                struct timeval tv;
                tv.tv_sec = timeoutMs / 1000;
                tv.tv_usec = (timeoutMs % 1000) * 1000;
                // timeoutMs <= 0 -> NULL = koi limit nahi
                struct timeval* tvPtr = timeoutMs > 0 ? &tv : nullptr;
                int ready = ::select(static_cast<int>(s) + 1, nullptr, &writable, nullptr, tvPtr);
                if (ready > 0) {
                    int soError = 0;
                    socklen_t len = sizeof(soError);
                    if (getsockopt(s, SOL_SOCKET, SO_ERROR,
                                   reinterpret_cast<char*>(&soError), &len) == 0 && soError == 0) {
                        ok = true;
                    } else {
                        lastError = "connection refused";
                    }
                } else if (ready == 0) {
                    lastError = "timed out after " + std::to_string(timeoutMs) + " ms";
                } else {
                    lastError = "select failed";
                }
            } else {
                lastError = "connection refused";
            }
        }
        if (!ok) {
            closeNative(s);
            continue;
        }
        setNonBlocking(s, false);
        connected = s;
        break;
    }

    freeaddrinfo(result);

    if (connected == kInvalidSocket)
        throw DbError("connect failed: cannot connect to " + where + " (" + lastError + ")");

#ifdef _WIN32
    handle_ = static_cast<unsigned long long>(connected);
#else
    fd_ = connected;
#endif
}

void SocketStream::waitFor(bool forWrite, int timeoutMs, const char* what)
{
    if (timeoutMs <= 0) return;                 // koi limit nahi
#ifdef _WIN32
    const NativeSocket s = static_cast<NativeSocket>(handle_);
#else
    const NativeSocket s = fd_;
#endif
    for (;;) {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(s, &set);
        struct timeval tv;
        tv.tv_sec = timeoutMs / 1000;
        tv.tv_usec = (timeoutMs % 1000) * 1000;
#ifdef _WIN32
        int ready = ::select(0, forWrite ? nullptr : &set, forWrite ? &set : nullptr, nullptr, &tv);
#else
        int ready = ::select(static_cast<int>(s) + 1, forWrite ? nullptr : &set,
                             forWrite ? &set : nullptr, nullptr, &tv);
#endif
        if (ready > 0) return;
        if (ready == 0)
            throw DbError(std::string("socket: ") + what + " timed out after " +
                          std::to_string(timeoutMs) + " ms");
#ifndef _WIN32
        if (errno == EINTR) continue;
#endif
        throw DbError(std::string("socket: ") + what + " failed (select error)");
    }
}

void SocketStream::startTls(const std::string& host, bool verifyPeer, bool verifyHost)
{
    if (!isOpen()) throw DbError("tls: socket is not open");
#if !defined(NOVA_HAS_TLS)
    (void)host;
    (void)verifyPeer;
    (void)verifyHost;
    throw DbError("TLS support off hai (NOVA_ENABLE_TLS=ON se build karo)");
#else
    if (ssl_ != nullptr) throw DbError("tls: handshake pehle hi ho chuka hai");

    SSL_CTX* ctx = SSL_CTX_new(TLS_client_method());
    if (ctx == nullptr)
        throw DbError("tls: SSL_CTX_new failed: " + tlsLastError("unknown OpenSSL error"));
    SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
    (void)SSL_CTX_set_default_verify_paths(ctx);
    SSL_CTX_set_verify(ctx, verifyPeer ? SSL_VERIFY_PEER : SSL_VERIFY_NONE, nullptr);
    SSL_CTX_set_mode(ctx, SSL_MODE_AUTO_RETRY | SSL_MODE_ENABLE_PARTIAL_WRITE |
                              SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER);

    SSL* ssl = SSL_new(ctx);
    if (ssl == nullptr) {
        SSL_CTX_free(ctx);
        throw DbError("tls: SSL_new failed: " + tlsLastError("unknown OpenSSL error"));
    }

#ifdef _WIN32
    const int nativeFd = static_cast<int>(static_cast<NativeSocket>(handle_));
#else
    const int nativeFd = static_cast<int>(fd_);
#endif
    if (SSL_set_fd(ssl, nativeFd) != 1) {
        const std::string why = tlsLastError("SSL_set_fd failed");
        SSL_free(ssl);
        SSL_CTX_free(ctx);
        throw DbError("tls: SSL_set_fd failed: " + why);
    }

    // SNI — cloud providers (Neon/Render/Supabase) isi par certificate chunte hain.
    if (!host.empty()) (void)SSL_set_tlsext_host_name(ssl, host.c_str());

    if (verifyHost) {
        X509_VERIFY_PARAM* param = SSL_get0_param(ssl);
        if (param != nullptr) {
            X509_VERIFY_PARAM_set_hostflags(param, X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
            const int ok = looksLikeIp(host) ? X509_VERIFY_PARAM_set1_ip_asc(param, host.c_str())
                                             : X509_VERIFY_PARAM_set1_host(param, host.c_str(), 0);
            if (ok != 1) {
                const std::string why = tlsLastError("bad hostname");
                SSL_free(ssl);
                SSL_CTX_free(ctx);
                throw DbError("tls: hostname verify set nahi hua (" + host + "): " + why);
            }
        }
    }

    const int rc = SSL_connect(ssl);
    if (rc != 1) {
        const long verify = SSL_get_verify_result(ssl);
        std::string why = tlsLastError("handshake failed");
        if (verify != X509_V_OK) {
            why += " (certificate: ";
            why += X509_verify_cert_error_string(verify);
            why += ")";
        }
        ERR_clear_error();
        SSL_free(ssl);
        SSL_CTX_free(ctx);
        throw DbError("tls: handshake failed with " + host + ": " + why);
    }

    ssl_ = ssl;
    sslCtx_ = ctx;
#endif
}

void SocketStream::write(const void* data, std::size_t size)
{
    if (!isOpen()) throw DbError("socket: write on a closed connection");
    const char* bytes = static_cast<const char*>(data);
    std::size_t sent = 0;

#if defined(NOVA_HAS_TLS)
    if (ssl_ != nullptr) {
        SSL* ssl = static_cast<SSL*>(ssl_);
        while (sent < size) {
            const int n = SSL_write(ssl, bytes + sent,
                                    static_cast<int>(std::min<std::size_t>(size - sent, 1u << 20)));
            if (n > 0) {
                sent += static_cast<std::size_t>(n);
                continue;
            }
            const int err = SSL_get_error(ssl, n);
            if (err == SSL_ERROR_WANT_WRITE) {
                waitFor(true, writeTimeoutMs_, "write");
                continue;
            }
            if (err == SSL_ERROR_WANT_READ) {
                waitFor(false, writeTimeoutMs_, "write");
                continue;
            }
            throw DbError("socket: TLS write failed (connection lost)");
        }
        return;
    }
#endif

    while (sent < size) {
        waitFor(true, writeTimeoutMs_, "write");
#ifdef _WIN32
        int n = ::send(static_cast<NativeSocket>(handle_), bytes + sent,
                       static_cast<int>(size - sent), 0);
        if (n <= 0) throw DbError("socket: send failed (connection lost)");
#else
        ssize_t n = ::send(fd_, bytes + sent, size - sent, 0);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            throw DbError("socket: send failed (connection lost)");
        }
#endif
        sent += static_cast<std::size_t>(n);
    }
}

void SocketStream::readExact(void* data, std::size_t size)
{
    if (!isOpen()) throw DbError("socket: read on a closed connection");
    char* bytes = static_cast<char*>(data);
    std::size_t got = 0;

#if defined(NOVA_HAS_TLS)
    if (ssl_ != nullptr) {
        SSL* ssl = static_cast<SSL*>(ssl_);
        while (got < size) {
            const int n = SSL_read(ssl, bytes + got,
                                   static_cast<int>(std::min<std::size_t>(size - got, 1u << 20)));
            if (n > 0) {
                got += static_cast<std::size_t>(n);
                continue;
            }
            const int err = SSL_get_error(ssl, n);
            if (err == SSL_ERROR_WANT_READ) {
                waitFor(false, readTimeoutMs_, "read");
                continue;
            }
            if (err == SSL_ERROR_WANT_WRITE) {
                waitFor(true, readTimeoutMs_, "read");
                continue;
            }
            throw DbError("socket: connection closed by the server");
        }
        return;
    }
#endif

    while (got < size) {
        waitFor(false, readTimeoutMs_, "read");
#ifdef _WIN32
        int n = ::recv(static_cast<NativeSocket>(handle_), bytes + got,
                       static_cast<int>(size - got), 0);
        if (n <= 0) throw DbError("socket: connection closed by the server");
#else
        ssize_t n = ::recv(fd_, bytes + got, size - got, 0);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            throw DbError("socket: connection closed by the server");
        }
#endif
        got += static_cast<std::size_t>(n);
    }
}

std::string SocketStream::readExact(std::size_t size)
{
    std::string out(size, '\0');
    if (size > 0) readExact(&out[0], size);
    return out;
}

} // namespace nova
