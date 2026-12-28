// ============================================================
//  nova::tls — OpenSSL wrapper (private, sirf nova ke andar)
// ============================================================

#include "TlsInternal.hpp"

#if defined(NOVA_HAS_TLS)

#include <openssl/err.h>
#include <openssl/ssl.h>

namespace nova {
namespace tls {

struct Context {
    SSL_CTX* ctx = nullptr;
};

struct Conn {
    SSL* ssl = nullptr;
};

std::string lastError()
{
    const unsigned long code = ERR_get_error();
    if (code == 0) return std::string();
    char buf[256];
    ERR_error_string_n(code, buf, sizeof(buf));
    return std::string(buf);
}

Context* contextCreate(const std::string& certFile, const std::string& keyFile, std::string& error)
{
    SSL_CTX* ctx = SSL_CTX_new(TLS_server_method());
    if (ctx == nullptr) {
        error = "TLS context ban nahi raha: " + lastError();
        return nullptr;
    }

    SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
    SSL_CTX_set_options(ctx, SSL_OP_NO_COMPRESSION);

    if (SSL_CTX_use_certificate_chain_file(ctx, certFile.c_str()) != 1) {
        error = "certificate load nahi hua (" + certFile + "): " + lastError();
        SSL_CTX_free(ctx);
        return nullptr;
    }
    if (SSL_CTX_use_PrivateKey_file(ctx, keyFile.c_str(), SSL_FILETYPE_PEM) != 1) {
        error = "private key load nahi hui (" + keyFile + "): " + lastError();
        SSL_CTX_free(ctx);
        return nullptr;
    }
    if (SSL_CTX_check_private_key(ctx) != 1) {
        error = "certificate aur private key match nahi karte: " + lastError();
        SSL_CTX_free(ctx);
        return nullptr;
    }

    Context* out = new Context();
    out->ctx = ctx;
    return out;
}

void contextDestroy(Context* ctx)
{
    if (ctx == nullptr) return;
    if (ctx->ctx != nullptr) SSL_CTX_free(ctx->ctx);
    delete ctx;
}

Conn* connCreate(Context* ctx, std::intptr_t fd)
{
    if (ctx == nullptr || ctx->ctx == nullptr) return nullptr;
    SSL* ssl = SSL_new(ctx->ctx);
    if (ssl == nullptr) return nullptr;
    // Windows SOCKET 64-bit hota hai — int me truncate hone se galat socket se jud jata
    if (fd > 2147483647 || fd < 0) {
        SSL_free(ssl);
        return nullptr;
    }
    if (SSL_set_fd(ssl, static_cast<int>(fd)) != 1) {
        SSL_free(ssl);
        return nullptr;
    }
    Conn* conn = new Conn();
    conn->ssl = ssl;
    return conn;
}

void connDestroy(Conn* conn)
{
    if (conn == nullptr) return;
    if (conn->ssl != nullptr) SSL_free(conn->ssl);
    delete conn;
}

namespace {

// SSL_get_error -> hamara code
int mapSslError(SSL* ssl, int result)
{
    const int err = SSL_get_error(ssl, result);
    switch (err) {
        case SSL_ERROR_WANT_READ: return -1;
        case SSL_ERROR_WANT_WRITE: return -2;
        case SSL_ERROR_ZERO_RETURN: return 0;
        default: return -3;
    }
}

} // namespace

int connAccept(Conn* conn)
{
    if (conn == nullptr || conn->ssl == nullptr) return -3;
    const int r = SSL_accept(conn->ssl);
    if (r == 1) return 1;
    return mapSslError(conn->ssl, r);
}

int connRead(Conn* conn, char* buf, int len)
{
    if (conn == nullptr || conn->ssl == nullptr) return -3;
    const int r = SSL_read(conn->ssl, buf, len);
    if (r > 0) return r;
    return mapSslError(conn->ssl, r);
}

int connWrite(Conn* conn, const char* buf, int len)
{
    if (conn == nullptr || conn->ssl == nullptr) return -3;
    const int r = SSL_write(conn->ssl, buf, len);
    if (r > 0) return r;
    return mapSslError(conn->ssl, r);
}

void connShutdown(Conn* conn)
{
    if (conn == nullptr || conn->ssl == nullptr) return;
    SSL_shutdown(conn->ssl);
}

} // namespace tls
} // namespace nova

#else // !NOVA_HAS_TLS — NOVA_ENABLE_TLS=OFF se build hua hai

// Stubs: OpenSSL link hi nahi hai. contextCreate hamesha fail hota hai,
// isliye Server::setCertificate() ke baad start() tlsError() ke saath false deta hai.
// Server.cpp / Client.cpp inhi functions ko call karte hain — unhe badalna nahi padta.

namespace nova {
namespace tls {

struct Context {};
struct Conn {};

std::string lastError() { return std::string(); }

Context* contextCreate(const std::string&, const std::string&, std::string& error)
{
    error = "TLS support off hai (build NOVA_ENABLE_TLS=OFF ke saath hua hai)";
    return nullptr;
}

void contextDestroy(Context*) {}

Conn* connCreate(Context*, std::intptr_t) { return nullptr; }
void connDestroy(Conn*) {}

int connAccept(Conn*) { return -3; }
int connRead(Conn*, char*, int) { return -3; }
int connWrite(Conn*, const char*, int) { return -3; }
void connShutdown(Conn*) {}

} // namespace tls
} // namespace nova

#endif // NOVA_HAS_TLS
